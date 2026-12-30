#ifndef HPVR_QUEST_CPU_ONLY
#include "quest_scene.h"
#include "quest_draw_count.h"
#include "quest_audio.h"
#include "quest_reflections.h"
#include "quest_planar_mirror.h"
#include "quest_load_trace.h"

#include <android/log.h>

#include "hogwarts_frag.spv.h"
#include "wood_trace_vert.spv.h"
#include "wood_trace_frag.spv.h"
#include "panel_vert.spv.h"
#include "panel_frag.spv.h"
#include "world_surface_vert.spv.h"
#include "world_plain_frag.spv.h"
#include "world_masked_frag.spv.h"
#include "world_plain_fog_frag.spv.h"
#include "hogwarts_vert.spv.h"
#include "mirror_vert.spv.h"
#include "mirror_frag.spv.h"
#include "mirror_veil_frag.spv.h"
#include "mirror_capture_frag.spv.h"
#include "particle_frag.spv.h"
#include "particle_fx_frag.spv.h"
#include "particle_vert.spv.h"
#include "wand_frag.spv.h"
#include "wand_vert.spv.h"
#else
#include "hpvr/quest_gesture.h"
#include "hpvr/quest_spell_targets.h"
#include <cstdio>
#ifndef HPVR_ENABLE_QUIDDITCH_RUNTIME // host cook/verify loads the match metadata too
#define HPVR_ENABLE_QUIDDITCH_RUNTIME 1
#endif
#endif

#include "hpvr/hp1_gesture_c.h"
#include "hpvr/hp1_package_linker.h"
#include "hpvr/hp1_abyss_lighting.h"
#include "hpvr/hp1_authored_environment.h"
#include "hpvr/quest_lighting.h"
#include "hpvr/quest_package_resource.h"
#include "hpvr/quest_view.h"
#include "hpvr/quest_frontend.h"
#include "hpvr/quest_campaign_progress.h"
#include "hpvr/quest_campaign_travel.h"
#if defined(_WIN32)
#include "hpvr/quest_pcvr_paths.h"  // PCVR host
#endif
#include "hpvr/quest_level_select_ui.h"
#include "hpvr/quest_chest.h"
#include "hpvr/quest_basic_cast.h"
#include "hpvr/quest_cast_permissions.h"
#include "hpvr/quest_target_marker.h"
#include "hpvr/quest_target_tracking.h"
#include "hpvr/quest_voice_hint.h"
#include "hpvr/quest_voice_spells.h"
#include "hpvr/quest_original_spell.h"
#include "hpvr/quest_spell_types.h"
#include "hpvr/quest_fixture_effects.h"
#include "hpvr/quest_ambient_effects.h"
#include "hpvr/quest_world_fx.h"
#include "hpvr/quest_particle_render.h"
#include "hpvr/quest_gameplay_visuals.h"
#include "hpvr/quest_pawn_fx.h"
#include "hpvr/quest_debris.h"
#include "hpvr/quest_projectile_visuals.h"  // stable ids for director spikes/shots
#include "hpvr/quest_loose_beans.h"
#if defined(HPVR_DEVELOPER_MAPS)&&defined(HPVR_PCVR)
#include "hpvr/quest_bench_probes.h"  // desk bench probes
#include <cstring>
#include <mutex>
#endif
#include "hpvr/quest_random_frogs.h"
#include "hpvr/quest_spawn_visuals.h"  // DragonBush bean arcs
#include "hpvr/quest_inc_b.h"  // SpawnThingyBeanVelocity
#include "quest_perf_switch.h"
#include "hpvr/quest_collision_grid.h"
#include "hpvr/quest_perf_budget.h"  // preview-row draw culling
#include "hpvr/quest_mesh_cache.h"
#include "hpvr/quest_view_window.h"  // mirror and sky window culling
#include "hpvr/quest_static_world.h"  // static world cache
#include "hpvr/quest_creature_director.h"  // creature_sys vocabulary of the snare room
#include "hpvr/quest_snare_room.h"
#include "hpvr/quest_effects_clock.h"
#include "hpvr/quest_surface_pass.h"
#include "hpvr/hp1_dynamic_lightmap.h"
#include "hpvr/quest_actor_light.h"
#include "hpvr/quest_mover_visibility.h"
#include "hpvr/quest_prop_motion.h"
#include "hpvr/quest_death_transition.h"
#include "hpvr/quest_asset_cache.h"
#include "hpvr/quest_reflection_math.h"
#include "hpvr/quest_abyss_fog.h"
#include "hpvr/quest_cinematic.h"
#include "hpvr/quest_map_events.h"
// data-driven Lev3_PreDungeon rules.
#include "hpvr/quest_predungeon.h"
#include "hpvr/quest_merchant.h"  // merchant::DecideBumpSale
#include "hpvr/quest_gnome_ambush.h"
#include "hpvr/quest_tut1_peeves.h"
#include "hpvr/quest_haptics.h"
#include "hpvr/quest_gnome.h"
#include "hpvr/quest_peeves_battle.h"
#include "hpvr/quest_peeves_projectile.h"
#include "hpvr/quest_malfoy.h"
#include "hpvr/quest_fluffy_level.h"
#include "hpvr/quest_firecracker.h"
#include "hpvr/quest_patrol_spline.h"
#include "hpvr/quest_classmates.h"
#include "hpvr/quest_gnome_visibility.h"
#include "hpvr/quest_vertex_layout.h"
#include "hpvr/quest_authored_pose.h"
#include "hpvr/quest_award_facing.h"
#include "hpvr/quest_grid_push.h"
#include "hpvr/quest_grid_motion.h"
#include "hpvr/quest_flow.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_hogfront3.h"
#include "hpvr/quest_hogfront2.h"
#include "hpvr/quest_dungeon.h"
#include "hpvr/quest_house_points.h"
#include "hpvr/quest_perfect_skip.h"
// File scope, before quest_dungeonb_scene.inl is included
// inside the anonymous namespace.
#include "hpvr/quest_dungeonb.h"
#include "hpvr/quest_broom_flight.h"
#include "hpvr/quest_broom_lesson.h"
#include "hpvr/quest_broom_session.h"
#include "hpvr/quest_broom_trial.h"
#include "hpvr/quest_blockers.h"
#include "hpvr/quest_block_volumes.h"
#include "hpvr/quest_remchase.h"
#include "hpvr/quest_remchase_scene.h"
#if HPVR_ENABLE_QUIDDITCH_RUNTIME
#include "hpvr/quest_quid_bridge.h"
#include "hpvr/quest_quid2_story.h"
#endif
#include "hpvr/quest_quid2_fidelity.h" // census-only, outside the runtime guard (the cook uses it)
#include "hpvr/quest_flykeys.h"
#include "hpvr/quest_flykeys_scene.h"
#include "hpvr/quest_charms_lesson.h"
#include "hpvr/quest_creature_director.h"  // creature director
#include "hpvr/quest_creature_owners.h"  // one owner per creature actor class
#include "hpvr/quest_troll_chapter.h"
#include "hpvr/quest_troll_presentation.h"
#include "hpvr/quest_chess_map.h"  // wizard chess board
#include "hpvr/quest_chess_session.h"
#include "hpvr/quest_chess_space.h"
#include "hpvr/quest_final_runtime.h"
#include "hpvr/quest_final_presentation.h" // cues, cutscene fades
#include "hpvr/quest_snapes_office.h" // Snapes_Office ending
#include "hpvr/quest_lesson_speech.h"
#include "hpvr/quest_charms_block.h"
// Lev2_Fire2 descriptor and creature controllers.
#include "hpvr/quest_fire2.h"
#include "hpvr/quest_fire2_spiky_bush.h"
#include "hpvr/quest_fire2_doxie.h"
#include "hpvr/quest_fire2_fire_crab.h"
#include "hpvr/quest_roll_log.h"
#include "hpvr/quest_pain_zone.h"
#include "hpvr/quest_fire1_level.h"
#include "hpvr/quest_cutscene_camera.h"
#include "hpvr/quest_cutscene_fade.h"
#include "hpvr/quest_cutscene_cast.h"
#include "hpvr/quest_mesh_variants.h"
#include "hpvr/quest_npc_controllers.h"  // ambient animals, teacher poses, mover nav riders
#include "hpvr/quest_world_audio.h"
#include "hpvr/quest_effect_mixer.h"
#include "hpvr/quest_effect_sources.h" // actor/slot for legacy one-shots
// Lumos spell and gargoyle reveal (quest_lumos_scene.inl).
#include "hpvr/quest_gargoyle.h"
#include "hpvr/quest_lumos.h"
#include "hpvr/quest_lumos_reveal.h"
#include "hpvr/quest_lev3_intro.h"
#include "hpvr/quest_sneak_session.h"
#include "hpvr/quest_floor_surface.h"
#include "hpvr/quest_reverb.h"
#include "hpvr/quest_bush_wither.h"
#include "hpvr/quest_tutorial_doors.h"
#include "hpvr/quest_sneak_tower.h"  // tower finale cast, vase Trigger, whispered incantations
#include "hpvr/quest_sneak2.h"  // ElevatorTrigger/ElevatorMover, cutscene fades
#include "hpvr/quest_subtitles.h"
#include "quest_challenge_movers.h"
#include "quest_challenge_zones.h"

#include <algorithm>
#include <bit>
#include <chrono>  // vault landing cost in the log
#include <unordered_map>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <exception>
#include <functional>
#include <iterator>
#include <iomanip>
#include <sstream>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <type_traits>
#include <vector>

namespace hpvr::quest {
// The full campaign ships the Quidditch matches (maps 13 and 21).
#if !HPVR_ENABLE_QUIDDITCH_RUNTIME
static_assert(!kShipFullCampaign,"HPVR_SHIP_CAMPAIGN needs HPVR_ENABLE_QUIDDITCH_RUNTIME");
#endif
namespace {

constexpr char kLogTag[] = "HPVR.Quest";
constexpr float kMetersPerUnrealUnit = 0.02F;
constexpr float kTau = 6.28318530717958647692F;
constexpr std::uint32_t kPolyNotSolid = 0x00000008U;
constexpr float kWalkableNormalY = 0.64F;
// Backing panel plus every glyph of a full notice.
constexpr std::size_t kErrorNoticeVertexCapacity=6*(1+kErrorNoticeLines*kErrorNoticeColumns);
constexpr float kGroundContactEpsilonMeters = 0.006F;
constexpr float kStageReferenceFootY = -42.0F * kMetersPerUnrealUnit;
constexpr float kStageGroundSearchDownMeters = 0.45F;
constexpr float kStageGroundSearchUpMeters = 0.32F;
// Engine.Pawn MaxStepHeight 25 uu: what a walking pawn steps onto
// without a jump. The step is still refused when the raised capsule has no room.
constexpr float kWalkStepUpMeters = 25.0F * 0.02F;
constexpr float kPlayerEyeHeightMeters = 0.815F;
constexpr float kPlayerCapsuleRadiusMeters =
    kPlayerEyeHeightMeters * (15.0F / 40.75F);
constexpr float kPlayerCapsuleHalfHeightMeters =
    kPlayerEyeHeightMeters * (42.0F / 40.75F);
constexpr float kCollisionMaximumSubstepMeters = 0.08F;
constexpr std::uint32_t kMaximumTriangles =
    HPVR_HP1_BSP_MAX_SLICE_TRIANGLES;
constexpr std::int32_t kFireTextureReference = 72;
constexpr std::int32_t kHarryActorReference = 603;
// 256 is only the Vulkan minimum for maxImageArrayLayers; every Quest and desktop GPU
// reports 2048 and CreateGpu checks the device limit. The 26 full-size folio cards need the room.
constexpr std::uint32_t kMaximumCombinedTextureLayers = 512;
constexpr std::uint32_t kCharacterAnimationFrameCount = 16;
constexpr float kCharacterAnimationFramesPerSecond = 10.0F;
constexpr float kWandLengthMeters = 0.34F;
constexpr float kTemplateRibbonWidthMeters = 0.006F;
constexpr float kTrailRibbonWidthMeters = 0.012F;
constexpr float kFlipendoMissDistanceMeters = 18.0F;
// The projectile's class default Speed (spellIncendio 500 uu/s, spellFlip 600).
constexpr float SpellSpeedMetersPerSecond(GestureSpell spell){
    return SpellProjectileSpeedUnits(spell)*kMetersPerUnrealUnit;
}
constexpr const OriginalSpellStyle& SpellParticleStyle(GestureSpell spell){
    return spell==GestureSpell::Incendio?kIncendioSpellStyle:kFlipendoSpellStyle;
}
constexpr float kFlipendoImpactSeconds = 2.1F;

#ifdef HPVR_QUEST_CPU_ONLY
#define HPVR_LOGI(...) do { std::printf(__VA_ARGS__); std::puts(""); } while (false)
#define HPVR_LOGE(...) do { std::printf(__VA_ARGS__); std::puts(""); } while (false)
#else
#define HPVR_LOGI(...) __android_log_print(ANDROID_LOG_INFO, kLogTag, __VA_ARGS__)
#define HPVR_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, kLogTag, __VA_ARGS__)
#endif

struct GpuVertex {
    float position[3];
    float texture_uv[2];
    float lightmap_uv[2];
    std::uint32_t texture_layer;
    std::uint32_t polygon_flags;
    std::uint32_t has_lightmap;
    std::uint32_t packed_light;
};

struct CollisionTriangle {
    std::array<std::array<float, 3>, 3> vertices{};
    std::array<float, 3> minimum{};
    std::array<float, 3> maximum{};
    std::array<float, 3> normal{};
};

static_assert(sizeof(GpuVertex) == 44);
static_assert(offsetof(GpuVertex, texture_uv) == 12);
static_assert(offsetof(GpuVertex, lightmap_uv) == 20);
static_assert(offsetof(GpuVertex, texture_layer) == 28);
static_assert(offsetof(GpuVertex, has_lightmap) == 36);
static_assert(offsetof(GpuVertex, packed_light) == 40);

struct WandGpuVertex {
    float position[3];
    float color[4];
};

struct WandPushConstants {
    std::array<float, 16> model_view_projection;
    std::array<float, 4> color_multiplier;
};

struct ParticleGpuVertex {
    float position[3];
    float texture_uv[2];
    float color[4]{1,1,1,1};
};

struct ParticlePushConstants {
    std::array<float, 16> model_view_projection;
    std::array<float, 4> tint;
    std::uint32_t texture_layer{};
    std::array<std::uint32_t,3> padding{};
    std::array<float,4> uv_rect{0,0,1,1};
};

struct DoorDraw {
    movers::Placement placement;
    movers::Motion motion;
    bool passable=false;  // authored bCollideActors / bBlockPlayers False: never blocks Harry
    bool ignore_encroach=false,encroach_ghost=false;  // ME_IgnoreWhenEncroach (quest_mover_encroach.inl)
    bool challenge=false,collision_only=false,two_sided=false,cutscene_hold=false;
    float open_seconds=1,close_seconds=1;
    std::int32_t actor_reference=0;
    std::string initial_state;
    bool looping=false,loop_started=false,grid=false,completion_sent=false;
    float hold=0,stay_open=0,grid_increment=1.28F;
    // Bound from the owned census at load, never stored in prepared geometry.
    // delay_pending is a DelayTime wait before an authored open starts.
    float delay=0,delay_pending=0;
    float other_time=0; // OtherTime: TriggerPound's pause at the open end.
    bool retail_key_bound=false,keyed_open_timed=false;  // retail KeyNum (quest_mover_route.inl), bound at load
    std::array<std::string,4> sounds{}; // MoverCue order: Opening, Opened, Closing, Closed.
    std::array<float,3> grid_offset{},grid_target{};
    // Transient physics/collision bookkeeping; prepared scenes and saves keep
    // their existing explicit layouts and re-evaluate support after loading.
    grid_motion::State grid_physics;
    std::size_t collision_first=std::numeric_limits<std::size_t>::max(),collision_count=0;
    std::uint32_t first_vertex{}, vertex_count{};
    std::array<float, 3> pivot{};
    std::array<float,3> open_offset{};
    float open_yaw = 0.0F;
    float phase = 0.0F;
    float duration = 1.0F;
    bool opening = false;
    std::string tag;
};

struct CharacterClip {
    std::uint32_t first_vertex{};
    float duration = 1.0F;
    std::uint32_t frame_count = kCharacterAnimationFrameCount;
};

struct CharacterDraw {
    bool player=false,flying=false;
    bool child_template = false;
    bool enabled = true;
    bool animation_loop = true;
    bool collision_disabled = false;
    // Instance eVulnerableToSpell; absent keeps the class default.
    std::optional<unsigned> vulnerability;
    float opacity=1; // Actor.Opacity <1: drawn in the ghost pass (Lev3_Quid2 InvisHarry). Runtime only, never cooked.
    std::map<std::string, CharacterClip> clips;
    std::string active_clip = "breathe";
    std::string authored_idle;  // map 0: IdleAnimName, drawn in place of "breathe"
    bool idles_in_scenes=true;  // CutIdleAnim is the same clip (or not authored)
    float authored_idle_time=-1;  // >=0: the pose time of authored_idle, instead of animation_time
    const classmates::Script* classmate=nullptr;  // map 6: idle / write / look by script
    float animation_time = 0.0F;
    float base_yaw = 0.0F;
    float yaw = 0.0F;
    float desired_yaw = 0.0F;
    std::uint32_t first_vertex = 0;
    std::uint32_t vertex_count = 0;
    std::int32_t actor_reference = 0;
    std::int32_t mesh_variant = 0;  // variant draw whose geometry this one holds (runtime only)
    std::string object_name;
    std::string class_name;
    std::array<float, 3> collision_center{};
    std::array<float, 3> base_origin{};
    std::array<float, 3> cutscene_offset{};
    std::array<float,3> visual_minimum{},visual_maximum{};
    float collision_radius = 0.25F;
    float collision_min_y = 0.0F;
    float collision_max_y = 1.7F;
    bool staged = false;
    // Load-pose bone sockets, body-local {forward,right,up} uu (BonePos('Dummy..') minus Location+PrePivot).
    std::vector<std::pair<std::string,std::array<float,3>>> bone_sockets;
    // hub5.fluffy only: "clip:function" -> MeshAnimNotify time (0..1) of the cooked clips.
    std::vector<std::pair<std::string,float>> anim_notifies;
};

using SceneLight = AuthoredLight;

struct ScriptTrigger {
    std::int32_t actor_reference = 0;
    std::array<float, 3> position{};
    float radius = 0.8F;
    float half_height = 1.0F;
    std::string object_name;
    std::string tag;
    std::string event;
    bool inside = false;
};

struct KnightDraw {
    std::array<float,3> origin{};
    float yaw=0,scale=1,time=0;
    std::uint32_t layer=0,first=0,count=0,frames=0;
    int last_sound_phase=-1;
    std::int32_t actor=-1;  // HProps.Knight reference: effect-mixer source
};
struct FlameEmitter {
    std::array<float, 3> position{};
    float phase = 0.0F;
    float scale = 1.0F;
    float sprite_m = 0.0F;  // a placed CandleF sprite of this size (quest_candle_sprites.inl), never cooked
    std::array<float, 3> wind{};  // BlowTorches, m/s2
};

struct GlowEmitter {
    std::array<float, 3> position{};
    float radius = 0.25F;
    float intensity = 0.5F;
    float phase = 0.0F;
};

struct CutsceneLocation {
    std::int32_t actor_reference = 0;
    std::string alias;
    std::array<float, 3> position{};
};

struct CutsceneTrack {
    float authored_yaw=0.0F;
    bool dialogue_waiting=false;
    std::size_t dialogue_index=0;
    unsigned cast_slot=0;
    std::int32_t speaking_actor=0;
    std::array<float, 3> position{};
    bool speaking = false;
    bool animating = false;
    std::int32_t actor_reference = 0;
    std::string alias;
    std::array<std::string, 40> commands;
    std::size_t next_command = 0;
    float delay_seconds = 0.0F;
    float move_seconds = 0.0F;
    float move_duration_seconds = 0.0F;
    std::array<float, 3> move_start{};
    std::array<float, 3> move_target{};
    std::string waiting_for;
    std::string idle_clip="breathe",walk_clip,talk_clip;
    // Retail CutScene pacing (HF2): MoveTo GroundSpeed (m/s), speech tail, CutTalkStart/EndAnim.
    float cut_speed=0,line_tail=0;
    std::string talk_start_clip,talk_end_clip,phase_clip;
    std::string emote_loop,emote_stop;bool emoting=false,unsupported=false;  // the Emotes[] entry being spoken; NO_SUPPORT logged
    std::int32_t phase_actor=0;
    cutscene_pacing::TalkPhase talk_phase{};
    bool retail_pacing=false;
    // baseChar CutDoTalk (CutTalkStartAnim once, loop CutTalkAnim, CutTalkEndAnim
    // once, then CutIdleAnim) and CutMoveTo at the cast's GroundSpeed. Only a map that binds
    // them (row 10, BindHogFront3CutsceneCast) sets these; empty/0 keep the interpreter default.
    std::string cut_talk_start_clip,cut_talk_end_clip;  // talk_start_clip/talk_end_clip are row 8's
    float walk_speed=0.0F;
    unsigned cut_talk_phase=0;  // 1 start anim, 2 talk loop, 3 end anim
    float move_speed_mps = 0.0F;  // GroundSpeed for Moveto (0: interpreter default)
    bool retail_moveto = false;   // baseChar CutMovingTo: horizontal at GroundSpeed, 0.1 s cue poll, gravity on z
    float fall_mps = 0.0F;        // retail_moveto fall speed under zone gravity
    bool moving = false;
    bool finished = false;
    bool camera = false;
};

struct IntroCutscene {
    bool harry_released=false, control_released=false;
    std::string object_name;
    std::array<float,3> trigger_position{};
    float trigger_radius=0;
    float trigger_width=0,trigger_height=0,trigger_yaw=0;
    bool trigger_box=false;
    std::string camera_target;
    std::vector<CutsceneTrack> tracks;
    std::vector<CutsceneLocation> locations;
    std::set<std::string> cues;
    std::array<float, 3> camera_position{};
    float camera_speed = 0.2F;
    bool camera_speed_set = false;  // CamSpeed seen; BaseCam starts a scene at 1.0
    float camera_prox = 15.0F;      // CutCameraProx (NORMAL_PROXIMITY, CamProx)
    std::size_t executed_commands = 0;
    std::size_t spoken_lines = 0;
    bool available = false;
    bool play_on_load = false;
    bool playing = false;
    bool camera_active = false;
    bool camera_position_valid = false;
};

std::string AsciiFold(std::string_view value);
// The scene has a FadeIn line of its own (bDelayLevelFadeIn).
bool CutsceneHasFadeIn(const IntroCutscene& scene){
    for(const auto& track:scene.tracks)for(const auto& line:track.commands)
        if(line.size()>=6&&AsciiFold(std::string_view(line).substr(0,6))=="fadein")return true;
    return false;
}
bool ReleaseCutsceneControlIfReady(IntroCutscene& scene){
    if(!scene.playing||scene.control_released||!scene.harry_released||scene.camera_active)return false;
    scene.control_released=true;return true;
}
bool FinishJumpCameraTour(IntroCutscene& scene){
    // CutScene54's independent camera tour can outlast the spoken lesson.
    // Once its authored CutEnd cue arrives, skip only that camera's remaining
    // tour, keeping RELEASE and Trigger HelpWithJumping after its WAITFOR.
    if(scene.object_name!="cutscene54"||!scene.cues.contains("cutend"))return false;
    bool changed=false;
    for(auto& track:scene.tracks)if(track.camera&&!track.finished){
        for(auto i=track.next_command;i<track.commands.size();++i)
            if(AsciiFold(track.commands[i])=="waitfor cutend"){
                track.next_command=i+1;track.moving=false;track.delay_seconds=0;
                track.waiting_for.clear();scene.camera_active=false;changed=true;break;
            }
    }
    return changed;
}
std::optional<unsigned> SelectStoryEncounter(unsigned stage,const std::array<IntroCutscene,4>& scenes,
                                            const std::array<float,3>& head,bool filch_seen=false){
    const auto near=[&](unsigned i,float radius){const auto& p=scenes[i].trigger_position;
        const std::array<float,3> d{head[0]-p[0],head[1]-p[1],head[2]-p[2]};
        return std::hypot(d[0],d[2])<radius&&std::abs(d[1]-kPlayerEyeHeightMeters)<2.0F;};
    // Draco greets Harry at the entrance; Filch is a separate later approach.
    if((stage==12||stage==14)&&near(1,7.0F))return 1;
    if(stage>=16&&!filch_seen&&near(0,scenes[0].trigger_radius+1.0F))return 0;
    if(stage>=16&&stage<20&&stage%2==0){const auto i=(stage-12)/2;
        if(near(i,scenes[i].trigger_radius+0.26F))return i;
        if(i==3){
            const auto& scene=scenes[i];
            auto d=std::array<float,3>{head[0]-scene.trigger_position[0],head[1]-scene.trigger_position[1]-kPlayerEyeHeightMeters,head[2]-scene.trigger_position[2]};
            const float c=std::cos(scene.trigger_yaw),s=std::sin(scene.trigger_yaw);
            const float x=d[0]*c-d[2]*s,z=d[0]*s+d[2]*c;
            if(scene.trigger_box&&std::abs(x)<scene.trigger_width+.3F&&std::abs(z)<scene.trigger_radius+.3F&&
               std::abs(d[1])<scene.trigger_height+kPlayerCapsuleHalfHeightMeters)return i;
            // Saved C32 players may already be beyond the missed doorway.
            // Recover only along the authored route INSIDE the classroom,
            // never merely because Hermione's encounter has finished.
            for(const auto& loc:scene.locations)if(AsciiFold(loc.alias)=="locname0"||AsciiFold(loc.alias)=="locname1"||AsciiFold(loc.alias)=="locname2"){
                const auto dx=head[0]-loc.position[0],dz=head[2]-loc.position[2];
                if(std::hypot(dx,dz)<3.0F&&std::abs(head[1]-loc.position[1]-kPlayerEyeHeightMeters)<3)return i;
            }
        }
    }
    return std::nullopt;
}

struct ChildWaypoint {
    std::array<float, 3> position{};
    float pause = 0.0F;
    bool destroy = false;
};
struct ChildChoice { std::int32_t model_reference{}; float speed = 4.4F; };
struct ChildSpawner {
    std::string tag;
    std::vector<ChildChoice> choices;
    std::vector<ChildWaypoint> path;
    std::size_t next_choice = 0;
};
struct ChildInstance {
    std::int32_t model_reference{};
    std::size_t spawner{}, waypoint = 1;
    std::array<float, 3> position{};
    float speed = 4.4F, yaw = 0.0F, age = 0.0F, pause = 0.0F;
    bool active = true;
};
struct TimedSceneEvent { float time{}; std::string tag; };
struct ChildSystem {
    std::vector<wand::Hp1ActorVisual> prototypes;
    std::vector<ChildSpawner> spawners;
    std::map<std::string, std::vector<TimedSceneEvent>> dispatchers;
    std::vector<TimedSceneEvent> pending;
    std::vector<ChildInstance> actors;
    float time = 0.0F;
    std::size_t spawned = 0, destroyed = 0, ground_misses = 0;
};

struct AmbientLoopEmitter {std::size_t loop=0;std::array<float,3> position{};float radius=0,volume=0;};
struct WorldMetadata {
    ChildSystem children;
    std::vector<SceneLight> lights;
    std::vector<FlameEmitter> flames;
    std::vector<GlowEmitter> glows;
    std::vector<ScriptTrigger> triggers;
    wand::Hp1PcmSound ambient_sound;
    wand::Hp1MpegSound wand_trace_sound;
    wand::Hp1MpegSound wand_start_sound;
    wand::Hp1MpegSound spell_cast_sound;
    wand::Hp1MpegSound incantation_sound;
    wand::Hp1PcmSound spell_hit_sound;
    std::vector<wand::Hp1MpegSound> cutscene_dialogue;
    IntroCutscene intro_cutscene;
    std::string ambient_object;
    std::array<float,3> ambient_position{};
    float ambient_radius=0,ambient_volume=0;
    // Positional ambient loops: loop 0 is ambient_sound, loop n>0 is ambient_loops[n-1].
    // HPSounds ambients are mostly MPEG: each extra loop carries whichever form loaded.
    std::vector<wand::Hp1PcmSound> ambient_loops;
    std::vector<wand::Hp1MpegSound> ambient_mpeg_loops;
    std::vector<AmbientLoopEmitter> ambient_loop_emitters;
    std::size_t actor_count = 0;
    std::size_t script_class_count = 0;
    std::size_t tagged_actor_count = 0;
    std::size_t event_actor_count = 0;
    std::size_t event_edge_count = 0;
    std::size_t ambient_actor_count = 0;
};

struct SpellProjectile {
    std::array<float, 3> origin{};
    std::array<float, 3> direction{0.0F, 0.0F, -1.0F};
    std::array<float, 3> impact_position{};
    SpellTargetResult target{};
    float distance_m = 0.0F;
    float terminal_distance_m = 0.0F;
    float impact_seconds = 0.0F;
    bool flying = false;
    bool impacting = false;
    // The target took the spell (baseSpell.SpawnHitEffects). A miss or an absorbed bolt only
    // Explode()s = Destroy(): its fly trail fades (destroyed(): LifeSpan 1, bEmit false), no hit burst.
    bool hit_effects = false;
    GestureSpell spell = GestureSpell::Flipendo; // Selects speed, particles and hit reaction.
};

struct LoadedCharacterMesh {
    std::vector<hpvr_hp1_skeletal_mesh_vertex> vertices;
    std::vector<hpvr_hp1_skeletal_animation_point> frames;
    std::vector<std::uint8_t> textures;
    hpvr_hp1_skeletal_mesh_report report{};
    hpvr_hp1_skeletal_animation_report animation_report{};
    std::uint32_t layer_base = 0;
};

struct LoadedStaticMesh {
    std::vector<hpvr_hp1_skeletal_mesh_vertex> vertices;
    std::vector<std::uint8_t> textures;
    hpvr_hp1_skeletal_mesh_report report{};
    std::uint32_t layer_base = 0;
    authored_pose::MeshFrame frame;  // Mesh.Origin / Mesh.Scale
};

static_assert(sizeof(WandGpuVertex) == 28);
static_assert(sizeof(WandPushConstants) == 80);
static_assert(sizeof(ParticleGpuVertex) == 36);
static_assert(sizeof(ParticlePushConstants) == 112);
static_assert(offsetof(ParticlePushConstants,uv_rect)==96);

constexpr std::array<WandGpuVertex, 6> kGuideQuad{{
    {{0.0F, -0.5F, 0.0F}, {1.0F, 1.0F, 1.0F, 1.0F}},
    {{1.0F, -0.5F, 0.0F}, {1.0F, 1.0F, 1.0F, 1.0F}},
    {{1.0F, 0.5F, 0.0F}, {1.0F, 1.0F, 1.0F, 1.0F}},
    {{0.0F, -0.5F, 0.0F}, {1.0F, 1.0F, 1.0F, 1.0F}},
    {{1.0F, 0.5F, 0.0F}, {1.0F, 1.0F, 1.0F, 1.0F}},
    {{0.0F, 0.5F, 0.0F}, {1.0F, 1.0F, 1.0F, 1.0F}},
}};

constexpr std::array<ParticleGpuVertex, 6> kParticleQuad{{
    {{0.0F, -0.5F, 0.0F}, {0.0F, 1.0F}},
    {{1.0F, -0.5F, 0.0F}, {0.0F, 0.0F}},
    {{1.0F, 0.5F, 0.0F}, {1.0F, 0.0F}},
    {{0.0F, -0.5F, 0.0F}, {0.0F, 1.0F}},
    {{1.0F, 0.5F, 0.0F}, {1.0F, 0.0F}},
    {{0.0F, 0.5F, 0.0F}, {1.0F, 1.0F}},
}};

std::vector<WandGpuVertex> BuildRadialGlowDiscVertices() {
    constexpr std::size_t kSegments = 24;
    constexpr float kMiddleRadius = 0.34F;
    constexpr float kMiddleAlpha = 0.52F;
    std::vector<WandGpuVertex> vertices;
    vertices.reserve(kSegments * 9U);
    const auto vertex = [](const float radius, const float angle,
                           const float alpha) {
        return WandGpuVertex{
            {0.5F + 0.5F * radius * std::cos(angle),
             0.5F * radius * std::sin(angle), 0.0F},
            {1.0F, 1.0F, 1.0F, alpha}};
    };
    const WandGpuVertex center{
        {0.5F, 0.0F, 0.0F}, {1.0F, 1.0F, 1.0F, 1.0F}};
    for (std::size_t index = 0; index < kSegments; ++index) {
        const float angle0 = kTau * static_cast<float>(index) /
                             static_cast<float>(kSegments);
        const float angle1 = kTau * static_cast<float>(index + 1U) /
                             static_cast<float>(kSegments);
        const auto middle0 = vertex(kMiddleRadius, angle0, kMiddleAlpha);
        const auto middle1 = vertex(kMiddleRadius, angle1, kMiddleAlpha);
        const auto outer0 = vertex(1.0F, angle0, 0.0F);
        const auto outer1 = vertex(1.0F, angle1, 0.0F);
        vertices.insert(vertices.end(), {
            center, middle0, middle1,
            middle0, outer0, outer1,
            middle0, outer1, middle1,
        });
    }
    return vertices;
}

bool NormalizeVector(const std::array<float, 3>& input,
                     std::array<float, 3>* const output) {
    if (output == nullptr) return false;
    const float length = std::sqrt(input[0] * input[0] +
                                   input[1] * input[1] +
                                   input[2] * input[2]);
    if (!std::isfinite(length) || length < 1.0e-5F) return false;
    *output = {input[0] / length, input[1] / length, input[2] / length};
    return true;
}

std::array<float, 3> RotateYaw(const std::array<float, 3>& value,
                               const float yaw) {
    const float cosine = std::cos(yaw);
    const float sine = std::sin(yaw);
    return {cosine * value[0] + sine * value[2], value[1],
            -sine * value[0] + cosine * value[2]};
}

std::string AsciiFold(std::string_view value) {
    std::string result(value);
    std::ranges::transform(result, result.begin(), [](unsigned char value) {
        return static_cast<char>(std::tolower(value));
    });
    return result;
}

std::array<float, 3> ActorLocalPosition(
    const wand::Hp1ActorVisual& actor,
    const hpvr_hp1_player_start_report& player_start,
    const float player_start_yaw) {
    const std::array<float, 3> package_position{
        actor.location_unreal.y * kMetersPerUnrealUnit,
        actor.location_unreal.z * kMetersPerUnrealUnit,
        -actor.location_unreal.x * kMetersPerUnrealUnit};
    return RotateYaw(
        {package_position[0] - player_start.position_m[0],
         package_position[1] - player_start.position_m[1],
         package_position[2] - player_start.position_m[2]},
        player_start_yaw);
}

std::array<float, 3> HsvLightColor(const std::uint8_t hue,
                                   const std::uint8_t saturation) {
    const float h = static_cast<float>(hue) * 6.0F / 255.0F;
    const float s = 1.0F - static_cast<float>(saturation) / 255.0F;
    const float chroma = s;
    const float x = chroma * (1.0F - std::abs(
        std::fmod(h, 2.0F) - 1.0F));
    std::array<float, 3> rgb{};
    if (h < 1.0F) rgb = {chroma, x, 0.0F};
    else if (h < 2.0F) rgb = {x, chroma, 0.0F};
    else if (h < 3.0F) rgb = {0.0F, chroma, x};
    else if (h < 4.0F) rgb = {0.0F, x, chroma};
    else if (h < 5.0F) rgb = {x, 0.0F, chroma};
    else rgb = {chroma, 0.0F, x};
    const float match = 1.0F - chroma;
    for (float& component : rgb) component += match;
    return rgb;
}

std::optional<wand::Hp1PcmSound> LoadNamedSound(
    const std::filesystem::path& package,
    std::string_view object_name) {
    const auto census = wand::inspect_hp1_sound_assets(package);
    if (census.status != wand::Hp1ProfileStatus::ok) return std::nullopt;
    for (const auto& sound : census.sounds) {
        if (sound.wave_bytes == 0 ||
            AsciiFold(sound.object_name) != AsciiFold(object_name)) continue;
        auto pcm = wand::load_hp1_pcm_sound(package, sound.sound_reference);
        if (pcm.status == wand::Hp1ProfileStatus::ok) return pcm;
    }
    return std::nullopt;
}

std::optional<wand::Hp1MpegSound> LoadNamedMpegSound(
    const std::filesystem::path& package,
    std::string_view object_name) {
    const auto census = wand::inspect_hp1_sound_assets(package);
    if (census.status != wand::Hp1ProfileStatus::ok) return std::nullopt;
    for (const auto& sound : census.sounds) {
        if (AsciiFold(sound.object_name) != AsciiFold(object_name)) continue;
        auto encoded = wand::load_hp1_mpeg_sound(
            package, sound.sound_reference);
        if (encoded.status == wand::Hp1ProfileStatus::ok) return encoded;
    }
    return std::nullopt;
}

bool LoadNamedMpegSounds(
    const std::filesystem::path& package,
    const std::array<std::string_view, 5>& names,
    std::vector<wand::Hp1MpegSound>* const output) {
    if (output == nullptr) return false;
    const auto census = wand::inspect_hp1_sound_assets(package);
    if (census.status != wand::Hp1ProfileStatus::ok) return false;
    output->clear();
    output->reserve(names.size());
    for (const auto name : names) {
        const auto found = std::ranges::find_if(
            census.sounds, [name](const auto& sound) {
                return AsciiFold(sound.object_name) == AsciiFold(name);
            });
        if (found == census.sounds.end()) return false;
        auto sound = wand::load_hp1_mpeg_sound(
            package, found->sound_reference);
        if (sound.status != wand::Hp1ProfileStatus::ok) return false;
        output->push_back(std::move(sound));
    }
    return true;
}

float SerializedFloat(const wand::Hp1ActorVisual& actor, std::string_view name,
                      std::int64_t index, float fallback) {
    for (const auto& p : actor.serialized_properties) {
        if (AsciiFold(p.name) == name && std::max<std::int64_t>(0,p.array_index) == index &&
            p.value.size() == 4) {
            float value;
            std::memcpy(&value,p.value.data(),4);
            if (std::isfinite(value)) return value;
        }
    }
    return fallback;
}
std::optional<unsigned> SerializedByte(const wand::Hp1ActorVisual& actor, std::string_view name) {
    for (const auto& p:actor.serialized_properties)
        if (AsciiFold(p.name)==name && p.value.size()==1) return p.value[0];
    return std::nullopt;
}
std::string SerializedName(const wand::Hp1ActorVisual& actor, std::string_view name) {
    for (const auto& p:actor.serialized_properties)
        if (AsciiFold(p.name)==name && p.text_value_serialized) return AsciiFold(p.text_value);
    return {};
}
// NHNick is drawn as a ghost, but his `auto state patrol` sets PHYS_Walking:
// he stands on the floor and follows it through his cutscene moves.
bool IsWalkingGhost(std::string_view folded_class){return folded_class=="harrypotter.nhnick";}
// Cutscene marks are Locations: fliers and anchored pawns take them as they are, walkers go to the floor below.
bool KeepsCutsceneHeight(bool flying,std::string_view folded_class){
    return (flying&&!IsWalkingGhost(folded_class))||authored_pose::HeightOf(folded_class).has_value();}
// A checkpoint yaw of a cast member; older saves hold the rest yaw.
void RestoreSavedYaw(CharacterDraw& actor,float saved,float player_start_yaw){
    actor.yaw=actor.desired_yaw=authored_pose::MigrateRestYaw(saved,actor.base_yaw,player_start_yaw);}
float SavedYaw(const CharacterDraw& actor,float player_start_yaw){
    return authored_pose::SaveYaw(actor.yaw,actor.base_yaw,player_start_yaw);}
// The placed pawn's own height properties; a cooked mesh variant uses the pawn it stands in for.
authored_pose::PlacedPawn PlacedPawnOf(const wand::Hp1ActorVisualCensus& census,std::int32_t reference){
    if(mesh_variants::IsReference(reference))reference=mesh_variants::TargetOf(reference);  // before the wider range below
    else if(gameplay_visuals::IsMeshVariantReference(reference))reference=gameplay_visuals::MeshVariantActor(reference);
    else if(bush_wither::IsVariantReference(reference))reference-=bush_wither::VariantReference(0);
    authored_pose::PlacedPawn placed;
    const auto source=std::ranges::find(census.actors,reference,&wand::Hp1ActorVisual::actor_reference);
    if(source==census.actors.end())return placed;
    placed.physics=SerializedByte(*source,"physics");
    if(source->collision_height_serialized)placed.collision_height=source->collision_height;
    for(const auto& p:source->serialized_properties)
        if(p.boolean_value_serialized&&AsciiFold(p.name)=="balignbottom")placed.align_bottom=p.boolean_value;
    return placed;
}
// Target.LockOn / ChooseSpell read the placed actor's eVulnerableToSpell.
// Resolved after the prepared cache so its character schema stays fixed.
void ApplyActorVulnerability(const wand::Hp1ActorVisualCensus& census,std::vector<CharacterDraw>& draws){
    for(auto& draw:draws){
        const auto source=std::ranges::find_if(census.actors,[&](const auto& a){return a.actor_reference==draw.actor_reference;});
        draw.vulnerability=source==census.actors.end()?std::nullopt:SerializedByte(*source,"evulnerabletospell");
    }
}
bool LoadChildSystem(const wand::Hp1ActorVisualCensus& census,
                     const hpvr_hp1_player_start_report& start, float yaw, ChildSystem* output) {
    ChildSystem result;
    std::map<std::string,const wand::Hp1ActorVisual*> points;
    std::map<std::int32_t,std::int32_t> model_ids;
    for (const auto& actor:census.actors) {
        if (AsciiFold(actor.qualified_class_name)=="engine.patrolpoint")
            points.emplace(AsciiFold(actor.object_name),&actor);
        if (AsciiFold(actor.qualified_class_name)!="engine.dispatcher" ||
            !AsciiFold(actor.tag).starts_with("momdis")) continue;
        std::map<std::int64_t,std::string> events;
        for (const auto& p:actor.serialized_properties)
            if (AsciiFold(p.name)=="outevents" && p.text_value_serialized &&
                !p.text_value.empty() && AsciiFold(p.text_value)!="none")
                events.emplace(std::max<std::int64_t>(0,p.array_index),AsciiFold(p.text_value));
        float elapsed=0;
        for (const auto& [index,event]:events) {
            elapsed+=std::max(0.0F,SerializedFloat(actor,"outdelays",index,0));
            result.dispatchers[AsciiFold(actor.tag)].push_back({elapsed,event});
        }
    }
    for (const auto& actor:census.actors) {
        if (AsciiFold(actor.qualified_class_name)!="hpbase.triggerspwnbschronppnt") continue;
        auto next=SerializedName(actor,"startpatrolpoint_objectname");
        // Unrouted, unreferenced KidPath7 is not invented as a visible actor.
        if (next.empty() || next=="none") continue;
        ChildSpawner spawner;
        spawner.tag=AsciiFold(actor.tag);
        std::set<std::string> visited;
        const wand::Hp1ActorVisual* first=nullptr;
        while (!next.empty() && next!="none") {
            if (!visited.insert(next).second || visited.size()>64 || !points.contains(next)) return false;
            const auto& point=*points.at(next);
            if (!first) first=&point;
            bool destroy=false;
            for(const auto& p:point.serialized_properties)
                if (AsciiFold(p.name)=="bdestroypawn" && p.boolean_value_serialized) destroy=p.boolean_value;
            spawner.path.push_back({ActorLocalPosition(point,start,yaw),
                std::max(0.0F,SerializedFloat(point,"pausetime",0,0)),destroy});
            if(destroy) break;
            next=SerializedName(point,"nextpatrol_objectname");
        }
        if(spawner.path.size()<2 || !first) return false;
        for(const auto& p:actor.serialized_properties) {
            if(AsciiFold(p.name)!="basechartospawn" || !p.object_reference_serialized ||
                p.object_reference==0) continue;
            if(!model_ids.contains(p.object_reference)) {
                wand::Hp1ActorVisual prototype;
                prototype.actor_reference=0x10000000+static_cast<std::int32_t>(result.prototypes.size());
                prototype.class_reference=p.object_reference;
                prototype.location_serialized=true;
                prototype.location_unreal=first->location_unreal;
                prototype.object_name="ScriptChildModel"+std::to_string(result.prototypes.size());
                for(const auto& part:p.object_path) {
                    if(!prototype.qualified_class_name.empty()) prototype.qualified_class_name+='.';
                    prototype.qualified_class_name+=part;
                }
                model_ids.emplace(p.object_reference,prototype.actor_reference);
                result.prototypes.push_back(prototype);
            }
            spawner.choices.push_back({model_ids.at(p.object_reference),
                std::clamp(SerializedFloat(actor,"basechargroundspeed",
                    std::max<std::int64_t>(0,p.array_index),220)*kMetersPerUnrealUnit,0.2F,8.0F)});
        }
        if(spawner.choices.empty()) return false;
        result.spawners.push_back(std::move(spawner));
    }
    if(result.dispatchers.size()!=4 || result.spawners.size()!=8 || result.prototypes.empty()) return false;
    HPVR_LOGI("[hpvr.quest.children.data] status=READY dispatchers=%zu spawners=%zu models=%zu source=OWNED_PATROL_CHAINS",
        result.dispatchers.size(),result.spawners.size(),result.prototypes.size());
    *output=std::move(result);
    return true;
}

bool LoadIntroCutscene(
    const wand::Hp1ActorVisualCensus& census,
    const hpvr_hp1_player_start_report& player_start,
    const float player_start_yaw,
    IntroCutscene* const output, const std::string& object_name="cutscene4",bool tutorial=true) {
    if (output == nullptr) return false;
    auto scene = std::ranges::find_if(
        census.actors, [&](const auto& actor) {
            return AsciiFold(actor.qualified_class_name) ==
                       "hpbase.cutscene" &&
                   AsciiFold(actor.object_name) == AsciiFold(object_name);
        });
    // Later castle maps (Lev3_DungeonB) have no CutScene0: the
    // map-start scene is the bLevelLoadStarts one (DungeonB CutScene6).
    if (scene == census.actors.end() && !tutorial && AsciiFold(object_name) == "cutscene0")
        scene = std::ranges::find_if(census.actors, [](const auto& actor) {
            return AsciiFold(actor.qualified_class_name) == "hpbase.cutscene" &&
                std::ranges::any_of(actor.serialized_properties, [](const auto& p) {
                    return AsciiFold(p.name) == "blevelloadstarts" && p.boolean_value_serialized && p.boolean_value; });
        });
    if (scene == census.actors.end()) return false;

    std::array<CutsceneTrack, 10> tracks{};
    std::array<bool, 10> track_present{};
    struct LocationReference {
        std::int32_t actor_reference{};
        std::string alias;
    };
    std::vector<LocationReference> location_references;
    bool play_on_load = false;
    for (const auto& property : scene->serialized_properties) {
        const auto property_name = AsciiFold(property.name);
        if (property_name == "blevelloadstarts" &&
            property.boolean_value_serialized) {
            play_on_load = property.boolean_value;
        } else if (property_name == "cast" &&
                   property.object_reference_serialized &&
                   property.text_value_serialized) {
            if(property.object_reference==0)continue;
            const std::size_t index = property.array_index < 0
                ? 0U : static_cast<std::size_t>(property.array_index);
            if (index >= tracks.size() || track_present[index]) return false;
            tracks[index].actor_reference = property.object_reference;
            tracks[index].cast_slot=static_cast<unsigned>(index);
            tracks[index].alias = property.text_value;
            tracks[index].camera =
                AsciiFold(property.text_value).find("cam") !=
                std::string::npos;
            track_present[index] = true;
        } else if (property_name == "locs" &&
                   property.object_reference_serialized &&
                   property.text_value_serialized) {
            location_references.push_back(
                {property.object_reference, property.text_value});
        } else if (property_name.size() == 11U &&
                   property_name.starts_with("cast") &&
                   property_name.ends_with("script") &&
                   property.text_value_serialized) {
            const char digit = property_name[4];
            if (digit < '0' || digit > '9') return false;
            const std::size_t track_index =
                static_cast<std::size_t>(digit - '0');
            const std::size_t command_index = property.array_index < 0
                ? 0U : static_cast<std::size_t>(property.array_index);
            if (command_index >= tracks[track_index].commands.size() ||
                !tracks[track_index].commands[command_index].empty()) {
                return false;
            }
            tracks[track_index].commands[command_index] = property.text_value;
        }
    }
    IntroCutscene cutscene;
    cutscene.object_name=AsciiFold(object_name);
    cutscene.trigger_position=ActorLocalPosition(*scene,player_start,player_start_yaw);
    cutscene.trigger_radius=scene->collision_radius*kMetersPerUnrealUnit;
    cutscene.trigger_height=scene->collision_height*kMetersPerUnrealUnit;
    cutscene.trigger_yaw=authored_pose::HeadingYaw(player_start_yaw,static_cast<float>(scene->rotation_units[1]));  // box axes
    for(const auto& p:scene->serialized_properties){
        if(AsciiFold(p.name)=="collisionwidth"&&p.value.size()==4){float width=0;std::memcpy(&width,p.value.data(),4);
            if(std::isfinite(width)&&width>0&&width<10000)cutscene.trigger_width=width*kMetersPerUnrealUnit;}
        if(AsciiFold(p.name)=="collidetype"&&p.value.size()==1)cutscene.trigger_box=p.value[0]==2;
    }
    cutscene.play_on_load = play_on_load;
    for (std::size_t index = 0; index < tracks.size(); ++index) {
        if (track_present[index]) {
            const auto actor = std::ranges::find_if(census.actors,
                [&](const auto& a) { return a.actor_reference == tracks[index].actor_reference; });
            if (actor != census.actors.end()){
                tracks[index].position = ActorLocalPosition(*actor, player_start, player_start_yaw);
                tracks[index].authored_yaw=authored_pose::MeshYaw(player_start_yaw,static_cast<float>(actor->rotation_units[1]));
                const auto camera_class=AsciiFold(actor->qualified_class_name);
                tracks[index].camera=tracks[index].camera||camera_class.find("potcam")!=std::string::npos||camera_class=="hpbase.basecam";
            }
            cutscene.tracks.push_back(std::move(tracks[index]));
        }
    }
    for (const auto& reference : location_references) {
        if(reference.actor_reference==0)continue;
        const auto actor = std::ranges::find_if(
            census.actors, [&reference](const auto& item) {
                return item.actor_reference == reference.actor_reference;
            });
        if (actor == census.actors.end() || !actor->location_serialized) {
            return false;
        }
        cutscene.locations.push_back(
            {reference.actor_reference, reference.alias,
             ActorLocalPosition(*actor, player_start, player_start_yaw)});
    }
    if(cutscene.tracks.empty() || (tutorial&&cutscene.locations.empty()))return false;
    if(tutorial&&cutscene.object_name=="cutscene4" && (!cutscene.play_on_load ||
        cutscene.tracks.size()!=5U || cutscene.locations.size()!=21U))return false;
    cutscene.available = true;
    cutscene.playing = true;
    HPVR_LOGI(
        "[hpvr.quest.cutscene.data] status=READY object=%s "
        "source=SERIALIZED_ACTOR_PROPERTIES tracks=%zu locations=%zu "
        "play_on_load=%s interpreter=PARALLEL_UE1_SUBSET",
        cutscene.object_name.c_str(),cutscene.tracks.size(), cutscene.locations.size(),
        cutscene.play_on_load?"YES":"NO");
    *output = std::move(cutscene);
    return true;
}

// Each loop plays at the strongest of its emitters: (1-d/r)^2 times SoundVolume.
template<std::size_t N>
std::array<float,N> AmbientLoopGains(const std::vector<AmbientLoopEmitter>& emitters,const std::array<float,3>& listener){
    std::array<float,N> gains{};
    for(const auto& e:emitters){
        if(e.loop>=N||e.radius<=0)continue;
        const float d=std::hypot(listener[0]-e.position[0],listener[1]-e.position[1],listener[2]-e.position[2]);
        const float g=std::clamp(1-d/e.radius,0.0F,1.0F);
        gains[e.loop]=std::max(gains[e.loop],g*g*e.volume);
    }
    return gains;
}
// Load-time gain of ambient loop 0. On a kMapAuthoredAmbientLoops row every
// loop is heard only through its emitters: while any emitter is left, the per-frame
// AmbientLoopGains set loop 0 (0 when no emitter uses it). When the Cache/Audio filter
// left none - e.g. a missing MPEG PCM dropped all 26 Lev2_Quid1 crowd emitters - the
// per-frame gains never run, so loop 0 (the s_fire_loop fallback) must be silenced here.
// Rows that keep an emitter start at 1; map 3 starts silent.
float InitialAmbientLoopGain(unsigned map_id,const std::vector<AmbientLoopEmitter>& emitters){
    // No row plays loop 0 without an emitter: the fallback clip is authored nowhere.
    return map_id==3||emitters.empty()?0.0F:1.0F;
}
bool LoadWorldMetadata(
    const std::filesystem::path& data_root,
    const std::filesystem::path& map_package,
    const hpvr_hp1_player_start_report& player_start,
    const float player_start_yaw,
    WorldMetadata* const output) {
    if (output == nullptr) return false;
    const auto census = wand::inspect_hp1_actor_visuals(map_package);
    if (census.status != wand::Hp1ProfileStatus::ok) {
        HPVR_LOGE("[hpvr.quest.world] status=ACTOR_REJECTED error=%s",
                  census.error.c_str());
        return false;
    }
    WorldMetadata metadata;
    const bool tutorial=AsciiFold(map_package.stem().string())=="lev_tut1";
    if (tutorial&&!LoadChildSystem(census, player_start, player_start_yaw, &metadata.children)) return false;
    metadata.actor_count = census.actors.size();
    if (!LoadIntroCutscene(census, player_start, player_start_yaw,
                           &metadata.intro_cutscene,tutorial?"cutscene4":AsciiFold(map_package.stem().string())=="lev_tut2"?"cutscene10":
                           (AsciiFold(map_package.stem().string())=="lev_tut3b"||
                            AsciiFold(map_package.stem().string())==hogfront3::kStem)?"cutscene1":"cutscene0",tutorial)) {
        HPVR_LOGE("[hpvr.quest.cutscene.data] status=REJECTED "
                  "object=CutScene4");
        return false;
    }
    std::set<std::string> script_classes;
    std::map<std::string, std::size_t> tag_counts;
    struct AmbientCandidate {
        std::int32_t sound_reference{};
        float distance_squared{};
        std::array<float,3> position{};
        float radius=0,volume=0;
        bool emitter=false; // Engine.AmbientSound or Engine.ParticleFX, not a mover leftover.
    };
    std::vector<AmbientCandidate> ambient_candidates;
    const auto* ambient_descriptor=FindQuestMapByStem(map_package.filename().string());
    const unsigned ambient_map=ambient_descriptor?ambient_descriptor->id:~0U;
    const bool engine_light_defaults=wand::Hp1UsesEngineLightDefaults(map_package.stem().string());
    // Lev3_Quid2: crowd and fire loops are positional emitters (no head-locked s_fire_loop).
    const bool chapter_loops=quidditch::quid2::HasRetailPresentation(ambient_map);
    for (const auto& actor : census.actors) {
        script_classes.insert(AsciiFold(actor.qualified_class_name));
        if (actor.tag_serialized && !actor.tag.empty() &&
            AsciiFold(actor.tag) != "none") {
            ++metadata.tagged_actor_count;
            ++tag_counts[AsciiFold(actor.tag)];
        }
        if (actor.event_serialized && !actor.event.empty() &&
            AsciiFold(actor.event) != "none") {
            ++metadata.event_actor_count;
        }
        // Lev2_HogFront: fields left at Engine.Light class defaults are real lights.
        const wand::Hp1ActorVisual* light_actor = &actor;
        wand::Hp1ActorVisual defaulted_light;
        if (engine_light_defaults && actor.location_serialized &&
            AsciiFold(actor.qualified_class_name) == "engine.light") {
            defaulted_light = actor;
            wand::Hp1ApplyEngineLightDefaults(defaulted_light);
            light_actor = &defaulted_light;
        }
        if (light_actor->location_serialized &&
            AsciiFold(light_actor->qualified_class_name) == "engine.light" &&
            light_actor->light_brightness > 0 && light_actor->light_radius > 0) {
            const auto& light = *light_actor;
            const bool dark = std::ranges::any_of(light.serialized_properties,
                [](const auto& property) {
                    return AsciiFold(property.name) == "bdarklight" &&
                           property.boolean_value_serialized && property.boolean_value;
                });
            metadata.lights.push_back({
                ActorLocalPosition(light, player_start, player_start_yaw),
                HsvLightColor(light.light_hue, light.light_saturation),
                static_cast<float>(light.light_radius) * 25.0F *
                    kMetersPerUnrealUnit,
                static_cast<float>(light.light_brightness) / 255.0F * (dark ? -1.0F : 1.0F),
                light.light_effect,
                std::ranges::any_of(light.serialized_properties,[](const auto& property) {
                    return AsciiFold(property.name) == "bspeciallit" &&
                           property.boolean_value_serialized && property.boolean_value;
                })});
        }
        if (actor.location_serialized) {
            const std::string actor_class =
                AsciiFold(actor.qualified_class_name);
            if (actor_class == "hpparticle.torchfire02"||(!tutorial&&actor_class=="hpparticle.fire01")) {
                auto position =
                    ActorLocalPosition(actor, player_start, player_start_yaw);
                metadata.flames.push_back({
                    position,
                    static_cast<float>(actor.actor_reference & 255) *
                        0.071F,
                    2.4F});
                metadata.glows.push_back({
                    position, 0.34F, 0.55F,
                    static_cast<float>(actor.actor_reference & 255) *
                        0.043F});
                metadata.lights.push_back(
                    {position, {1.0F, 0.43F, 0.12F}, 4.8F, 1.0F});
            }
        }
        if (actor.location_serialized && actor.event_serialized &&
            !actor.event.empty() && AsciiFold(actor.event) != "none" &&
            actor.collision_radius > 0.0F) {
            metadata.triggers.push_back({
                actor.actor_reference,
                ActorLocalPosition(actor, player_start, player_start_yaw),
                actor.collision_radius * kMetersPerUnrealUnit,
                std::max(actor.collision_height * kMetersPerUnrealUnit,
                         0.8F),
                actor.object_name, actor.tag, actor.event, false});
        }
        if (actor.location_serialized && actor.ambient_sound_serialized &&
            actor.ambient_sound_reference != 0) {
            const auto local =
                ActorLocalPosition(actor, player_start, player_start_yaw);
            const auto cls=AsciiFold(actor.qualified_class_name);
            // Unserialized SoundRadius keeps Actor's default of 32.
            // Hub2.QuidditchCrowd (an AmbientSound) defaults to SoundRadius 24.
            const bool crowd=cls=="hub2.quidditchcrowd";
            const float radius=actor.sound_radius_serialized?actor.sound_radius:crowd?24.0F:32.0F;
            ambient_candidates.push_back({
                actor.ambient_sound_reference,
                local[0] * local[0] + local[1] * local[1] +
                    local[2] * local[2],local,
                (PlaysAuthoredAmbientLoops(ambient_map)||chapter_loops?radius:actor.sound_radius)*25.0F*kMetersPerUnrealUnit,float(actor.sound_volume)/255,
                chapter_loops?quidditch::quid2::IsAmbientEmitterClass(cls):cls=="engine.ambientsound"||cls=="engine.particlefx"||crowd}); // crowds are authored emitters; chapter loops (IsAmbientEmitterClass covers the crowd)
            ++metadata.ambient_actor_count;
        }
    }
    metadata.script_class_count = script_classes.size();
    for (const auto& actor : census.actors) {
        if (!actor.event_serialized) continue;
        const auto found = tag_counts.find(AsciiFold(actor.event));
        if (found != tag_counts.end()) metadata.event_edge_count += found->second;
    }

    std::ranges::sort(ambient_candidates, {},
                      &AmbientCandidate::distance_squared);
    const auto linked = wand::link_hp1_package_graph(data_root, map_package);
    if (linked.status != wand::Hp1PackageLinkStatus::ok) {
        HPVR_LOGE("[hpvr.quest.world] status=LINK_REJECTED error=%s",
                  linked.error.c_str());
        return false;
    }
    const std::string map_source = AsciiFold(map_package.stem().string());
    std::int32_t primary_reference=0;
    const auto load_candidate=[&](const AmbientCandidate& candidate)->std::optional<std::pair<wand::Hp1PcmSound,wand::Hp1MpegSound>>{
        if (candidate.sound_reference >= 0) return std::nullopt;
        const auto resolved = std::ranges::find_if(
            linked.imports, [&candidate, &map_source](const auto& import) {
                return AsciiFold(import.source_package) == map_source &&
                       import.source_reference == candidate.sound_reference &&
                       import.target_kind == wand::Hp1ImportTargetKind::export_object &&
                       import.target_reference > 0;
            });
        if (resolved == linked.imports.end()) return std::nullopt;
        const auto package = std::ranges::find_if(linked.graph.packages, [&resolved](const auto& item) {
            return item.kind == wand::Hp1ResolvedPackageKind::data_package &&
                   AsciiFold(item.package_name) == AsciiFold(resolved->target_package);
        });
        if (package == linked.graph.packages.end()) return std::nullopt;
        std::pair<wand::Hp1PcmSound,wand::Hp1MpegSound> sound;
        sound.first = wand::load_hp1_pcm_sound(package->path, resolved->target_reference);
        if (sound.first.status != wand::Hp1ProfileStatus::ok) {
            sound.second = wand::load_hp1_mpeg_sound(package->path, resolved->target_reference);
            if (sound.second.status != wand::Hp1ProfileStatus::ok) return std::nullopt;
        }
        return sound;
    };
    for (const auto& candidate : ambient_candidates) {
        if (candidate.sound_reference >= 0) continue;
        const auto resolved = std::ranges::find_if(
            linked.imports, [&candidate, &map_source](const auto& import) {
                return AsciiFold(import.source_package) == map_source &&
                       import.source_reference == candidate.sound_reference &&
                       import.target_kind ==
                           wand::Hp1ImportTargetKind::export_object &&
                       import.target_reference > 0;
            });
        if (resolved == linked.imports.end()) continue;
        const auto package = std::ranges::find_if(
            linked.graph.packages, [&resolved](const auto& item) {
                return item.kind == wand::Hp1ResolvedPackageKind::data_package &&
                       AsciiFold(item.package_name) ==
                           AsciiFold(resolved->target_package);
            });
        if (package == linked.graph.packages.end()) continue;
        auto sound = wand::load_hp1_pcm_sound(
            package->path, resolved->target_reference);
        if (sound.status != wand::Hp1ProfileStatus::ok) continue;
        metadata.ambient_object = sound.object_name;
        metadata.ambient_position=candidate.position;
        metadata.ambient_radius=candidate.radius;metadata.ambient_volume=candidate.volume;
        metadata.ambient_sound = std::move(sound);primary_reference=candidate.sound_reference;
        break;
    }
    // Every authored ambient emitter, grouped into one loop per distinct sound.
    // When no emitter's sound is PCM, loop 0 is the generic fallback, which
    // then has no emitter and stays silent on this map.
    if(PlaysAuthoredAmbientLoops(ambient_map)||chapter_loops){
        constexpr std::size_t kMaximumExtraLoops=3;
        std::vector<std::int32_t> loop_references{primary_reference};
        for(const auto& candidate:ambient_candidates){
            if(!candidate.emitter)continue;
            auto loop=static_cast<std::size_t>(std::ranges::find(loop_references,candidate.sound_reference)-loop_references.begin());
            if(loop==loop_references.size()){
                if(metadata.ambient_loops.size()>=kMaximumExtraLoops)continue;
                auto sound=load_candidate(candidate);if(!sound)continue;
                loop_references.push_back(candidate.sound_reference);
                metadata.ambient_loops.push_back(std::move(sound->first));metadata.ambient_mpeg_loops.push_back(std::move(sound->second));
            }
            metadata.ambient_loop_emitters.push_back({loop,candidate.position,candidate.radius,candidate.volume});
        }
        HPVR_LOGI("[hpvr.quest.audio.ambient] loops=%zu emitters=%zu",metadata.ambient_loops.size()+1,metadata.ambient_loop_emitters.size());
    }
    if (metadata.ambient_sound.status != wand::Hp1ProfileStatus::ok) {
        const auto fallback = LoadNamedSound(
            data_root / "Sounds/Ambient.uax", "s_fire_loop");
        if (fallback.has_value()) {
            metadata.ambient_object = fallback->object_name;
            metadata.ambient_sound = std::move(*fallback);
            HPVR_LOGI(
                "[hpvr.quest.audio.data] status=STREAM_WRAPPERS_DEFERRED "
                "fallback=%s",
                metadata.ambient_object.c_str());
        }
    }
    const auto magic_package = data_root / "Sounds/Magic_sfx.uax";
    auto wand_trace = LoadNamedMpegSound(
        magic_package, "spell_tracing_loop");
    auto wand_start = LoadNamedMpegSound(magic_package, "wand_ready_loop");
    auto cast = LoadNamedMpegSound(magic_package, "spell_cast");
    auto incantation = LoadNamedMpegSound(magic_package, "flipendo_no");
    auto hit = LoadNamedSound(magic_package, "s_spell_hit1");
    constexpr std::array<std::string_view, 5> kIntroDialogueNames{{
        "111DumbledoreInfo1",
        "111DumbledoreInfo2",
        "111DumbledoreInfo3",
        "111DumbledoreInfo4",
        "Dumbledore_01",
    }};
    const bool dialogue_loaded = LoadNamedMpegSounds(
        data_root / "Sounds/AllDialog.uax", kIntroDialogueNames,
        &metadata.cutscene_dialogue);
    if (!wand_trace.has_value() || !wand_start.has_value() ||
        !cast.has_value() || !incantation.has_value() || !hit.has_value() ||
        metadata.ambient_sound.status != wand::Hp1ProfileStatus::ok ||
        !dialogue_loaded) {
        HPVR_LOGE(
            "[hpvr.quest.audio.data] status=REJECTED ambient=%u "
            "wand_trace=%s wand_start=%s cast=%s voice=%s hit=%s "
            "cutscene_dialogue=%s",
            static_cast<unsigned>(metadata.ambient_sound.status),
            wand_trace.has_value() ? "YES" : "NO",
            wand_start.has_value() ? "YES" : "NO",
            cast.has_value() ? "YES" : "NO",
            incantation.has_value() ? "YES" : "NO",
            hit.has_value() ? "YES" : "NO",
            dialogue_loaded ? "YES" : "NO");
        return false;
    }
    metadata.wand_trace_sound = std::move(*wand_trace);
    metadata.wand_start_sound = std::move(*wand_start);
    metadata.spell_cast_sound = std::move(*cast);
    metadata.incantation_sound = std::move(*incantation);
    metadata.spell_hit_sound = std::move(*hit);
    HPVR_LOGI(
        "[hpvr.quest.cutscene.dialogue] status=READY package=AllDialog.uax "
        "clips=%zu names=111DumbledoreInfo1,111DumbledoreInfo2,"
        "111DumbledoreInfo3,111DumbledoreInfo4,Dumbledore_01",
        metadata.cutscene_dialogue.size());
    HPVR_LOGI(
        "[hpvr.quest.world] status=READY actors=%zu classes=%zu tags=%zu "
        "events=%zu event_edges=%zu triggers=%zu lights=%zu flames=%zu "
        "glows=%zu "
        "ambient_actors=%zu",
        metadata.actor_count, metadata.script_class_count,
        metadata.tagged_actor_count, metadata.event_actor_count,
        metadata.event_edge_count, metadata.triggers.size(),
        metadata.lights.size(), metadata.flames.size(), metadata.glows.size(),
        metadata.ambient_actor_count);
    HPVR_LOGI(
        "[hpvr.quest.audio.data] status=READY ambient=%s "
        "wand_trace=%s wand_start=%s cast=%s voice=%s hit=%s",
        metadata.ambient_object.c_str(),
        metadata.wand_trace_sound.object_name.c_str(),
        metadata.wand_start_sound.object_name.c_str(),
        metadata.spell_cast_sound.object_name.c_str(),
        metadata.incantation_sound.object_name.c_str(),
        metadata.spell_hit_sound.object_name.c_str());
    *output = std::move(metadata);
    return true;
}

bool TriangleHeightAtXZ(const GpuVertex* const triangle,
                        const float x,
                        const float z,
                        float* const output) {
    if (triangle == nullptr || output == nullptr) return false;
    const float ax = triangle[0].position[0];
    const float ay = triangle[0].position[1];
    const float az = triangle[0].position[2];
    const float bx = triangle[1].position[0];
    const float by = triangle[1].position[1];
    const float bz = triangle[1].position[2];
    const float cx = triangle[2].position[0];
    const float cy = triangle[2].position[1];
    const float cz = triangle[2].position[2];
    const float denominator =
        (bz - cz) * (ax - cx) + (cx - bx) * (az - cz);
    if (std::abs(denominator) <= 1.0e-7F) return false;
    const float u =
        ((bz - cz) * (x - cx) + (cx - bx) * (z - cz)) / denominator;
    const float v =
        ((cz - az) * (x - cx) + (ax - cx) * (z - cz)) / denominator;
    const float w = 1.0F - u - v;
    constexpr float kBarycentricEpsilon = 1.0e-4F;
    if (u < -kBarycentricEpsilon || v < -kBarycentricEpsilon ||
        w < -kBarycentricEpsilon) {
        return false;
    }
    *output = u * ay + v * by + w * cy;
    return std::isfinite(*output);
}

[[maybe_unused]] bool FindStageGroundHeight(const std::vector<GpuVertex>& map_vertices,
                           const std::uint32_t map_vertex_count,
                           const float x,
                           const float z,
                           float* const output) {
    if (output == nullptr || map_vertex_count == 0 ||
        map_vertex_count > map_vertices.size() ||
        map_vertex_count % 3 != 0 || !std::isfinite(x) ||
        !std::isfinite(z)) {
        return false;
    }
    const float minimum_y =
        kStageReferenceFootY - kStageGroundSearchDownMeters;
    const float maximum_y =
        kStageReferenceFootY + kStageGroundSearchUpMeters;
    float best = -std::numeric_limits<float>::infinity();
    for (std::size_t index = 0; index < map_vertex_count; index += 3) {
        const GpuVertex* const triangle = map_vertices.data() + index;
        if ((triangle[0].polygon_flags & kPolyNotSolid) != 0U) continue;
        const std::array<float, 3> ab{
            triangle[1].position[0] - triangle[0].position[0],
            triangle[1].position[1] - triangle[0].position[1],
            triangle[1].position[2] - triangle[0].position[2]};
        const std::array<float, 3> ac{
            triangle[2].position[0] - triangle[0].position[0],
            triangle[2].position[1] - triangle[0].position[1],
            triangle[2].position[2] - triangle[0].position[2]};
        const std::array<float, 3> cross{
            ab[1] * ac[2] - ab[2] * ac[1],
            ab[2] * ac[0] - ab[0] * ac[2],
            ab[0] * ac[1] - ab[1] * ac[0]};
        const float cross_length = std::sqrt(
            cross[0] * cross[0] + cross[1] * cross[1] +
            cross[2] * cross[2]);
        if (!std::isfinite(cross_length) || cross_length <= 1.0e-7F ||
            std::abs(cross[1]) / cross_length < kWalkableNormalY) {
            continue;
        }
        float minimum_x = triangle[0].position[0];
        float maximum_x = minimum_x;
        float minimum_z = triangle[0].position[2];
        float maximum_z = minimum_z;
        for (std::size_t vertex = 1; vertex < 3; ++vertex) {
            minimum_x = std::min(minimum_x, triangle[vertex].position[0]);
            maximum_x = std::max(maximum_x, triangle[vertex].position[0]);
            minimum_z = std::min(minimum_z, triangle[vertex].position[2]);
            maximum_z = std::max(maximum_z, triangle[vertex].position[2]);
        }
        if (x < minimum_x - kGroundContactEpsilonMeters ||
            x > maximum_x + kGroundContactEpsilonMeters ||
            z < minimum_z - kGroundContactEpsilonMeters ||
            z > maximum_z + kGroundContactEpsilonMeters) {
            continue;
        }
        float height = 0.0F;
        if (!TriangleHeightAtXZ(triangle, x, z, &height) ||
            height < minimum_y || height > maximum_y) {
            continue;
        }
        best = std::max(best, height);
    }
    if (!std::isfinite(best)) return false;
    *output = best;
    return true;
}

std::array<float, 3> AddVector(const std::array<float, 3>& left,
                               const std::array<float, 3>& right) {
    return {left[0] + right[0], left[1] + right[1],
            left[2] + right[2]};
}

std::array<float, 3> SubtractVector(const std::array<float, 3>& left,
                                    const std::array<float, 3>& right) {
    return {left[0] - right[0], left[1] - right[1],
            left[2] - right[2]};
}

std::array<float, 3> ScaleVector(const std::array<float, 3>& value,
                                 const float scale) {
    return {value[0] * scale, value[1] * scale, value[2] * scale};
}

float DotVector(const std::array<float, 3>& left,
                const std::array<float, 3>& right) {
    return left[0] * right[0] + left[1] * right[1] +
           left[2] * right[2];
}

std::vector<CollisionTriangle> BuildCollisionTriangles(
    const std::vector<GpuVertex>& map_vertices,
    const std::uint32_t map_vertex_count) {
    std::vector<CollisionTriangle> output;
    if (map_vertex_count == 0 || map_vertex_count > map_vertices.size() ||
        map_vertex_count % 3 != 0) {
        return output;
    }
    output.reserve(map_vertex_count / 3);
    for (std::size_t index = 0; index < map_vertex_count; index += 3) {
        const GpuVertex* const source = map_vertices.data() + index;
        if ((source[0].polygon_flags & kPolyNotSolid) != 0U) continue;
        CollisionTriangle triangle{};
        for (std::size_t vertex = 0; vertex < 3; ++vertex) {
            triangle.vertices[vertex] = {
                source[vertex].position[0], source[vertex].position[1],
                source[vertex].position[2]};
        }
        const auto edge_ab =
            SubtractVector(triangle.vertices[1], triangle.vertices[0]);
        const auto edge_ac =
            SubtractVector(triangle.vertices[2], triangle.vertices[0]);
        const std::array<float, 3> cross{
            edge_ab[1] * edge_ac[2] - edge_ab[2] * edge_ac[1],
            edge_ab[2] * edge_ac[0] - edge_ab[0] * edge_ac[2],
            edge_ab[0] * edge_ac[1] - edge_ab[1] * edge_ac[0]};
        if (!NormalizeVector(cross, &triangle.normal)) continue;
        triangle.minimum = triangle.vertices[0];
        triangle.maximum = triangle.vertices[0];
        for (std::size_t vertex = 1; vertex < 3; ++vertex) {
            for (std::size_t axis = 0; axis < 3; ++axis) {
                triangle.minimum[axis] = std::min(
                    triangle.minimum[axis], triangle.vertices[vertex][axis]);
                triangle.maximum[axis] = std::max(
                    triangle.maximum[axis], triangle.vertices[vertex][axis]);
            }
        }
        output.push_back(triangle);
    }
    return output;
}

bool CollisionTriangleHeightAtXZ(const CollisionTriangle& triangle,
                                 const float x,
                                 const float z,
                                 float* const output) {
    if (output == nullptr) return false;
    const auto& a = triangle.vertices[0];
    const auto& b = triangle.vertices[1];
    const auto& c = triangle.vertices[2];
    const float denominator =
        (b[2] - c[2]) * (a[0] - c[0]) +
        (c[0] - b[0]) * (a[2] - c[2]);
    if (std::abs(denominator) <= 1.0e-7F) return false;
    const float u =
        ((b[2] - c[2]) * (x - c[0]) +
         (c[0] - b[0]) * (z - c[2])) /
        denominator;
    const float v =
        ((c[2] - a[2]) * (x - c[0]) +
         (a[0] - c[0]) * (z - c[2])) /
        denominator;
    const float w = 1.0F - u - v;
    constexpr float kBarycentricEpsilon = 1.0e-4F;
    if (u < -kBarycentricEpsilon || v < -kBarycentricEpsilon ||
        w < -kBarycentricEpsilon) {
        return false;
    }
    *output = u * a[1] + v * b[1] + w * c[1];
    return std::isfinite(*output);
}

bool CollisionTriangleSupportHeightAtXZ(const CollisionTriangle& triangle,float x,float z,float* support,float* surface=nullptr){
    if(std::abs(triangle.normal[1])<kWalkableNormalY)return false;
    const float radius=kPlayerCapsuleRadiusMeters;
    float height=0,distance_squared=0;
    if(!CollisionTriangleHeightAtXZ(triangle,x,z,&height)){
        distance_squared=std::numeric_limits<float>::infinity();
        for(unsigned edge=0;edge<3;++edge){
            const auto& a=triangle.vertices[edge];const auto& b=triangle.vertices[(edge+1)%3];
            const float dx=b[0]-a[0],dz=b[2]-a[2],length=dx*dx+dz*dz;
            const float t=length>1e-10F?std::clamp(((x-a[0])*dx+(z-a[2])*dz)/length,0.0F,1.0F):0.0F;
            const float ex=x-a[0]-t*dx,ez=z-a[2]-t*dz,d=ex*ex+ez*ez;
            if(d<distance_squared){distance_squared=d;height=a[1]+t*(b[1]-a[1]);}
        }
    }
    if(distance_squared>=radius*radius)return false;
    if(surface)*surface=height;
    *support=height-radius+std::sqrt(std::max(0.0F,radius*radius-distance_squared));
    return std::isfinite(*support);
}

bool FindCollisionGroundHeight(
    const std::vector<CollisionTriangle>& triangles,
    const float x,
    const float z,
    const float current_foot,
    float* const output,
    const float step_up = kStageGroundSearchUpMeters,
    float* const contact = nullptr) {  // foot height of the round bottom resting on a slope
    if (output == nullptr || !std::isfinite(x) || !std::isfinite(z) ||
        !std::isfinite(current_foot)) {
        return false;
    }
    const float minimum_y =
        current_foot - kStageGroundSearchDownMeters;
    const float maximum_y =
        current_foot + step_up;
    const float radius=kPlayerCapsuleRadiusMeters;
    float best = -std::numeric_limits<float>::infinity();
    for (const auto& triangle : collision::Near(triangles, x - radius, x + radius, z - radius, z + radius)) {
        if (std::abs(triangle.normal[1]) < kWalkableNormalY ||
            x < triangle.minimum[0] - radius ||
            x > triangle.maximum[0] + radius ||
            z < triangle.minimum[2] - radius ||
            z > triangle.maximum[2] + radius) {
            continue;
        }
        // The lower hemisphere contacts the tread before the centre crosses
        // its riser. Follow that support envelope instead of treating stairs
        // as walls or teleporting the whole capsule up one step at a time.
        float support=0,surface=0;
        if(CollisionTriangleSupportHeightAtXZ(triangle,x,z,&support,&surface)&&
           surface>=minimum_y&&surface<=maximum_y&&support>=minimum_y){
            best=std::max(best,support);
            if(contact)*contact=std::max(*contact,support+(support>surface-.0001F?radius/std::abs(triangle.normal[1])-radius:0.F));
        }
    }
    if (!std::isfinite(best)) return false;
    *output = best;
    return true;
}

// FindPropGroundBelow with the drop limit as a parameter: a
// retail_moveto cutscene double searches without one (SnareCastFloorBelow).
bool FindPropGroundBelowWithin(
    const std::vector<CollisionTriangle>& triangles,
    const std::array<float, 3>& origin,
    const float kMaximumProbeDrop,
    float* const output) {
    if (output == nullptr || !(kMaximumProbeDrop >= 0.0F)) return false;
    constexpr float kMaximumProbeRise = 0.30F;
    constexpr std::array<std::array<float, 2>, 5> kOffsets{{
        {0.0F, 0.0F}, {-0.10F, 0.0F}, {0.10F, 0.0F},
        {0.0F, -0.10F}, {0.0F, 0.10F},
    }};
    for (const auto& offset : kOffsets) {
        const float x = origin[0] + offset[0];
        const float z = origin[2] + offset[1];
        float best = -std::numeric_limits<float>::infinity();
        for (const auto& triangle : collision::Near(triangles,
                 x - kGroundContactEpsilonMeters, x + kGroundContactEpsilonMeters,
                 z - kGroundContactEpsilonMeters, z + kGroundContactEpsilonMeters)) {
            if (std::abs(triangle.normal[1]) < kWalkableNormalY ||
                x < triangle.minimum[0] - kGroundContactEpsilonMeters ||
                x > triangle.maximum[0] + kGroundContactEpsilonMeters ||
                z < triangle.minimum[2] - kGroundContactEpsilonMeters ||
                z > triangle.maximum[2] + kGroundContactEpsilonMeters) {
                continue;
            }
            float height = 0.0F;
            if (!CollisionTriangleHeightAtXZ(triangle, x, z, &height) ||
                height > origin[1] + kMaximumProbeRise ||
                height < origin[1] - kMaximumProbeDrop) {
                continue;
            }
            best = std::max(best, height);
        }
        if (std::isfinite(best)) {
            *output = best;
            return true;
        }
    }
    return false;
}

bool FindPropGroundBelow(
    const std::vector<CollisionTriangle>& triangles,
    const std::array<float, 3>& origin,
    float* const output) {
    return FindPropGroundBelowWithin(triangles, origin, 3.0F, output);
}

std::array<float, 3> ClosestPointOnTriangle(
    const std::array<float, 3>& point,
    const CollisionTriangle& triangle) {
    const auto& a = triangle.vertices[0];
    const auto& b = triangle.vertices[1];
    const auto& c = triangle.vertices[2];
    const auto ab = SubtractVector(b, a);
    const auto ac = SubtractVector(c, a);
    const auto ap = SubtractVector(point, a);
    const float d1 = DotVector(ab, ap);
    const float d2 = DotVector(ac, ap);
    if (d1 <= 0.0F && d2 <= 0.0F) return a;

    const auto bp = SubtractVector(point, b);
    const float d3 = DotVector(ab, bp);
    const float d4 = DotVector(ac, bp);
    if (d3 >= 0.0F && d4 <= d3) return b;

    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0F && d1 >= 0.0F && d3 <= 0.0F) {
        return AddVector(a, ScaleVector(ab, d1 / (d1 - d3)));
    }

    const auto cp = SubtractVector(point, c);
    const float d5 = DotVector(ab, cp);
    const float d6 = DotVector(ac, cp);
    if (d6 >= 0.0F && d5 <= d6) return c;

    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0F && d2 >= 0.0F && d6 <= 0.0F) {
        return AddVector(a, ScaleVector(ac, d2 / (d2 - d6)));
    }

    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.0F && d4 - d3 >= 0.0F && d5 - d6 >= 0.0F) {
        const auto bc = SubtractVector(c, b);
        const float amount =
            (d4 - d3) / ((d4 - d3) + (d5 - d6));
        return AddVector(b, ScaleVector(bc, amount));
    }

    const float inverse = 1.0F / (va + vb + vc);
    return AddVector(
        a, AddVector(ScaleVector(ab, vb * inverse),
                     ScaleVector(ac, vc * inverse)));
}

// `contact` null: any overlap returns true at once. Otherwise every
// triangle is visited and the deepest overlap is reported (depth 0: none).
struct WallContact {
    float depth = 0.0F;
    std::array<float, 3> out{};  // unit way out of it
};
bool OverlapsCollisionWall(
    const std::vector<CollisionTriangle>& triangles,
    const std::array<float, 3>& center,
    WallContact* const contact = nullptr) {
    float nearest = std::numeric_limits<float>::infinity();
    const float segment_half =
        kPlayerCapsuleHalfHeightMeters - kPlayerCapsuleRadiusMeters;
    const std::array<std::array<float, 3>, 3> samples{{
        {center[0], center[1] - segment_half, center[2]},
        center,
        {center[0], center[1] + segment_half, center[2]},
    }};
    const float contact_radius =
        kPlayerCapsuleRadiusMeters - kGroundContactEpsilonMeters;
    const float radius_squared = contact_radius * contact_radius;
    for (const auto& triangle : collision::NearCapsule(triangles, center, kPlayerCapsuleRadiusMeters)) {
        const bool walkable=std::abs(triangle.normal[1]) >= kWalkableNormalY;
        if ((walkable && triangle.maximum[1]<=center[1]) ||
            center[0] + kPlayerCapsuleRadiusMeters < triangle.minimum[0] ||
            center[0] - kPlayerCapsuleRadiusMeters > triangle.maximum[0] ||
            center[1] + kPlayerCapsuleHalfHeightMeters <
                triangle.minimum[1] ||
            center[1] - kPlayerCapsuleHalfHeightMeters >
                triangle.maximum[1] ||
            center[2] + kPlayerCapsuleRadiusMeters < triangle.minimum[2] ||
            center[2] - kPlayerCapsuleRadiusMeters > triangle.maximum[2]) {
            continue;
        }
        for (const auto& sample : samples) {
            const auto closest = ClosestPointOnTriangle(sample, triangle);
            if(walkable && closest[1]<=center[1])continue;
            const auto delta = SubtractVector(sample, closest);
            if (DotVector(delta, delta) < radius_squared) {
                if (contact == nullptr) return true;
                if (const float squared = DotVector(delta, delta); squared < nearest) {
                    nearest = squared;
                    if (!NormalizeVector(delta, &contact->out)) contact->out = triangle.normal;
                }
            }
        }
    }
    if (contact != nullptr)
        contact->depth = std::isfinite(nearest) ? contact_radius - std::sqrt(nearest) : 0.0F;
    return std::isfinite(nearest);
}

// Movable walls contribute contacts, not a second ground query: their mesh
// does not contain the room floor. Sweep also catches airborne crossings.
void ResolveMoverContacts(const std::vector<CollisionTriangle>& triangles,
                          const std::array<float,3>& origin,LocomotionMove& move){
    const auto delta=move.displacement;const float length=std::sqrt(DotVector(delta,delta));
    const unsigned steps=std::max(1U,static_cast<unsigned>(std::ceil(length/.05F)));
    for(unsigned i=1;i<=steps;++i){
        const auto candidate=AddVector(origin,ScaleVector(delta,float(i)/steps));
        if(OverlapsCollisionWall(triangles,candidate)){
            move.displacement=ScaleVector(delta,float(i-1)/steps);++move.blocked_substeps;return;
        }
    }
}

#include "quest_step_edge.inl"  // step edges under the round bottom
bool TryCollisionPosition(
    const std::vector<CollisionTriangle>& triangles,
    const std::array<float, 3>& current,
    const std::array<float, 3>& horizontal_step,
    std::array<float, 3>* const output,
    bool* const grounded) {
    if (output == nullptr || grounded == nullptr) return false;
    auto candidate = AddVector(current, horizontal_step);
    const float current_foot =
        current[1] - kPlayerCapsuleHalfHeightMeters;
    float ground_height = 0.0F, contact = -std::numeric_limits<float>::infinity();
    *grounded = FindCollisionGroundHeight(
        triangles, candidate[0], candidate[2], current_foot,
        &ground_height, kWalkStepUpMeters, &contact);
    if (*grounded) {
        candidate[1] =
            ground_height + kPlayerCapsuleHalfHeightMeters;
    } else return false; // No gravity/jump yet: never walk unsupported into air.
    if (OverlapsCollisionWall(triangles, candidate)) {
        // The foot follows the slope under the capsule axis, so the
        // round bottom sinks r/n.y-r into it and meets the hidden risers where the
        // slope ends (Lev5_Chess walkway). Test those from the true contact height.
        bool rests = false;
        if (contact > ground_height + kGroundContactEpsilonMeters) {
            auto resting = candidate;
            resting[1] += contact - ground_height;
            rests = !OverlapsCollisionWall(triangles, resting);
        }
        // Or the round bottom rests on a step edge below it (quest_step_edge.inl).
        if (!rests && !step_edge::RestOnStepEdge(triangles, current, candidate)) return false;
    }
    *output = candidate;
    return true;
}

bool ResolveCollisionMovement(
    const std::vector<CollisionTriangle>& triangles,
    const std::array<float, 3>& capsule_center,
    const std::array<float, 3>& requested_displacement,
    LocomotionMove* const output) {
    if (output == nullptr || triangles.empty() ||
        !std::all_of(capsule_center.begin(), capsule_center.end(),
                     [](const float value) { return std::isfinite(value); }) ||
        !std::all_of(requested_displacement.begin(),
                     requested_displacement.end(),
                     [](const float value) { return std::isfinite(value); })) {
        return false;
    }
    *output = {};
    const std::array<float, 3> horizontal{
        requested_displacement[0], 0.0F, requested_displacement[2]};
    const float length = std::sqrt(
        horizontal[0] * horizontal[0] + horizontal[2] * horizontal[2]);
    if (length <= std::numeric_limits<float>::epsilon()) return true;
    const unsigned int substep_count = static_cast<unsigned int>(
        std::max(1.0F, std::ceil(
            length / kCollisionMaximumSubstepMeters)));
    const auto substep =
        ScaleVector(horizontal, 1.0F / static_cast<float>(substep_count));
    auto position = capsule_center;
    for (unsigned int step = 0; step < substep_count; ++step) {
        std::array<float, 3> candidate{};
        bool grounded = false;
        if (TryCollisionPosition(triangles, position, substep,
                                 &candidate, &grounded)) {
            position = candidate;
            output->grounded_substeps += grounded ? 1U : 0U;
            continue;
        }
        ++output->blocked_substeps;
        const auto before = position;
        for (const auto& slide :
             std::array<std::array<float, 3>, 2>{{
                 {substep[0], 0.0F, 0.0F},
                 {0.0F, 0.0F, substep[2]},
             }}) {
            if (std::abs(slide[0]) <=
                    std::numeric_limits<float>::epsilon() &&
                std::abs(slide[2]) <=
                    std::numeric_limits<float>::epsilon()) {
                continue;
            }
            if (TryCollisionPosition(triangles, position, slide,
                                     &candidate, &grounded)) {
                position = candidate;
                output->grounded_substeps += grounded ? 1U : 0U;
            }
        }
        // At a wall or corner met at a slant each axis alone goes a little deeper,
        // so the walk stopped dead or crept. UE1 MoveActor slides along the plane it hits (and the next one at a corner):
        // take what is left of the step along the deepest contact, up to three times, when that gets further. Every
        // result is still a checked, grounded position, and never a step back.
        const float got = std::hypot(position[0] - before[0], position[2] - before[2]);
        auto along = substep;
        for (unsigned bend = 0; bend < 3; ++bend) {
            WallContact hit;
            std::array<float, 3> n{};
            if (!OverlapsCollisionWall(triangles, AddVector(before, along), &hit) ||
                !NormalizeVector({hit.out[0], 0.0F, hit.out[2]}, &n)) break;
            const float into = DotVector(along, n);
            along = AddVector(along, ScaleVector(n, into < 0.0F ? -into + 0.0005F : hit.depth + 0.0005F));
            along[1] = 0.0F;
            if (DotVector(along, substep) <= 0.0F || std::hypot(along[0], along[2]) <= std::max(0.002F, 2.0F * got)) break;
            if (TryCollisionPosition(triangles, before, along, &candidate, &grounded)) {
                position = candidate;
                output->grounded_substeps += grounded ? 1U : 0U;
                break;
            }
        }
    }
    output->displacement = SubtractVector(position, capsule_center);
    return true;
}

bool GroundScriptActor(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& previous,
                       const std::array<float,3>& requested,bool following,std::array<float,3>* out){
    if(!out)return false;auto probe=requested;
    if(following)probe[1]=previous[1]+0.12F;
    float floor;
    if(!FindPropGroundBelow(triangles,probe,&floor))return false;
    *out=requested;(*out)[1]=floor;return true;
}
void GroundCutsceneCast(IntroCutscene& scene,std::vector<CharacterDraw>& actors,
                       const std::vector<CollisionTriangle>& triangles){
    for(auto& track:scene.tracks)if(!track.camera)for(auto& actor:actors)
        if(actor.actor_reference==track.actor_reference){
            if(KeepsCutsceneHeight(actor.flying,AsciiFold(actor.class_name)))continue;
            if(actor.actor_reference==1329||actor.actor_reference==1326)
                actor.yaw=actor.desired_yaw=track.authored_yaw;
            std::array<float,3> feet;
            if(GroundScriptActor(triangles,actor.base_origin,track.position,false,&feet)){
                track.position=feet;actor.cutscene_offset=SubtractVector(feet,actor.base_origin);
            }
            if(scene.object_name=="cutscene52"&&(actor.actor_reference==1329||actor.actor_reference==1326)){
                const auto d=SubtractVector(scene.trigger_position,track.position);
                actor.yaw=actor.desired_yaw=std::atan2(d[0],d[2]);
            }
        }
}

// CutScene0 supplies the missing intermediate Ron route. Keep only its
// authored movement/attention; no Harry capture or silent camera speech.
void MakeRonLead(IntroCutscene& scene){
    std::erase_if(scene.tracks,[](const auto& t){return t.actor_reference!=1348;});
    for(auto& track:scene.tracks){
        std::array<std::string,40> movement{};std::size_t i=0;
        for(const auto& cmd:track.commands)if(AsciiFold(cmd).starts_with("moveto "))movement[i++]=cmd;
        movement[i]="Face AllPath2";track.commands=movement;
    }
    scene.harry_released=scene.control_released=true;
}
const CutsceneLocation* RonDestination(const IntroCutscene& scene){
    for(const auto& loc:scene.locations)if(AsciiFold(loc.alias)=="ronhallloc")return &loc;
    return nullptr;
}
bool RonAtTwins(const IntroCutscene& lead,const std::vector<CharacterDraw>& actors){
    const auto* target=RonDestination(lead);if(!target)return false;
    for(const auto& actor:actors)if(actor.actor_reference==1348){
        const auto d=SubtractVector(AddVector(actor.base_origin,actor.cutscene_offset),target->position);
        return std::hypot(d[0],d[2])<.25F&&std::abs(d[1])<1.0F;
    }
    return false;
}
void ResumeRonLead(IntroCutscene& scene,const std::vector<CharacterDraw>& actors){
    for(auto& t:scene.tracks)for(const auto& a:actors)if(a.actor_reference==t.actor_reference){
        t.position=AddVector(a.base_origin,a.cutscene_offset);
        // Resume from the nearest authored route segment, not the old spawn.
        float nearest=1e9F;std::array<float,3> previous{};bool have_previous=false;
        for(std::size_t i=0;i<t.commands.size();++i){
            const auto cmd=AsciiFold(t.commands[i]);if(!cmd.starts_with("moveto "))continue;
            for(const auto& loc:scene.locations)if(AsciiFold(loc.alias)==cmd.substr(7)){
                auto closest=loc.position;
                if(have_previous){auto d=SubtractVector(loc.position,previous);
                    const auto delta=SubtractVector(t.position,previous);const float len=DotVector(d,d);
                    closest=AddVector(previous,ScaleVector(d,len>0?std::clamp(DotVector(delta,d)/len,0.0F,1.0F):0));}
                const auto delta=SubtractVector(t.position,closest);const float distance=DotVector(delta,delta);
                if(distance<=nearest){nearest=distance;t.next_command=i;}
                previous=loc.position;have_previous=true;
            }
        }
    }
    scene.playing=true;
}

std::int32_t BumpProfileActor(std::int32_t actor,unsigned stage,bool final_twins){
    if(actor==1672)return stage>=1?actor:0;
    if(actor==1510)return stage>=14?actor:0;
    if(actor==1329||actor==1326){
        if(stage<6)return 0;
        if(final_twins||stage>=11)return actor==1329?1477:1506;
        if(stage>=7)return actor==1329?1346:1233;
    }
    return actor;
}
std::optional<std::size_t> GameplayDialogueIndex(const FrontAssets& assets,const std::string& name){
    std::size_t index=FirstGameplayDialogueIndex(assets);
    for(std::size_t i=0;i<assets.gameplay_audio.size();++i){
        if(i==1)continue;
        if(AsciiFold(assets.gameplay_audio[i].object_name)==AsciiFold(name))return index;
        ++index;
    }
    return std::nullopt;
}
std::optional<std::array<float,3>> CinematicTarget(const IntroCutscene& scene,const std::vector<CharacterDraw>& actors){
    for(const auto& loc:scene.locations)if(AsciiFold(loc.alias)==scene.camera_target){
        for(const auto& actor:actors)if(actor.actor_reference==loc.actor_reference){
            auto p=AddVector(actor.base_origin,actor.cutscene_offset);p[1]+=.9F;return p;
        }
        return loc.position;
    }
    for(const auto& track:scene.tracks)if(AsciiFold(track.alias)==scene.camera_target){
        for(const auto& actor:actors)if(actor.actor_reference==track.actor_reference){
            auto p=AddVector(actor.base_origin,actor.cutscene_offset);p[1]+=.9F;return p;
        }
        auto p=track.position;if(!track.camera)p[1]+=.9F;return p;
    }
    return std::nullopt;
}
std::optional<std::array<float,3>> CharmsFirstPersonFocus(const IntroCutscene& scene,
                                                       const std::vector<CharacterDraw>& actors){
    if(scene.object_name=="cutscene1"){
        for(const auto& loc:scene.locations)if(AsciiFold(loc.alias)=="hpgoto")return loc.position;
    }
    if(scene.object_name=="cutscene6"&&!scene.harry_released){
        for(const auto& track:scene.tracks)if(AsciiFold(track.alias)=="hermione")return track.position;
    }
    if(scene.object_name=="cutscene51"||scene.object_name=="cutscene52"||
       scene.object_name=="cutscene53"||scene.object_name=="cutscene54"||
       scene.object_name=="cutscene3"||scene.object_name=="cutscene4")return CinematicTarget(scene,actors);
    return std::nullopt;
}
void FaceCharmsCinematicTarget(const IntroCutscene& scene,std::vector<CharacterDraw>& actors){
    const auto focus=CharmsFirstPersonFocus(scene,actors);
    if(!focus)return;
    for(auto& actor:actors)if(actor.player){
        const auto delta=SubtractVector(*focus,AddVector(actor.base_origin,actor.cutscene_offset));
        if(std::hypot(delta[0],delta[2])>.05F)actor.yaw=actor.desired_yaw=std::atan2(delta[0],delta[2]);
    }
}
void PlaceWaitingTwins(IntroCutscene scene,std::vector<CharacterDraw>& actors,
                       const std::vector<CollisionTriangle>& triangles){
    std::erase_if(scene.tracks,[](const auto& t){return t.actor_reference!=1329&&t.actor_reference!=1326;});
    GroundCutsceneCast(scene,actors,triangles);
    for(auto& actor:actors)if(actor.actor_reference==1329||actor.actor_reference==1326){
        const auto d=SubtractVector(scene.trigger_position,AddVector(actor.base_origin,actor.cutscene_offset));
        actor.yaw=actor.desired_yaw=std::atan2(d[0],d[2]);
    }
}

// A completed MOVETO leaves an actor standing, not running on the spot while
// waiting for another cast's cue or for the player to reach the next trigger.
void SettleStoppedActors(const IntroCutscene& scene,std::vector<CharacterDraw>& actors){
    for(auto& actor:actors){
        if(actor.actor_reference==2968||actor.actor_reference==3148||(actor.active_clip!="run"&&actor.active_clip!="walk"))continue;
        const bool moving=scene.playing&&std::ranges::any_of(scene.tracks,[&](const auto& t){
            return t.actor_reference==actor.actor_reference&&!t.finished&&t.moving;
        });
        if(!moving){actor.active_clip="breathe";actor.animation_time=0;}
    }
}
// CutScene6 swaps two different pairs in the retail map. Our canonical pair
// is staged, never asked to navigate through the intervening walls.
void PrepareTwinsTransfer(IntroCutscene& scene){
    std::erase_if(scene.tracks,[](const auto& t){return t.actor_reference!=1329&&t.actor_reference!=1326;});
    for(auto& t:scene.tracks)t.commands={};
    scene.harry_released=scene.control_released=true;
}
void PreparePeevesDeparture(IntroCutscene& scene){
    const auto mark=[&](std::string_view name)->std::array<float,3>{
        for(const auto& loc:scene.locations)if(AsciiFold(loc.alias)==name)return loc.position;
        return scene.trigger_position;
    };
    scene.camera_active=scene.camera_position_valid=true;
    scene.camera_position=mark("startcam");scene.camera_target="target";
    for(auto& t:scene.tracks){
        if(t.camera){
            t.position=scene.camera_position;t.commands={};
            const std::array<std::string,7> script{"Capture","PreFace Target","Cue CutStart",
                "WaitFor Leave","WaitFor CutEnd","CamRestore","Release"};
            std::copy(script.begin(),script.end(),t.commands.begin());
        }else if(t.actor_reference==kHarryActorReference){
            t.commands={};t.commands[0]="Capture";t.commands[1]="WaitFor CutEnd";t.commands[2]="Release";
        }else if(t.actor_reference==1346||t.actor_reference==1233){
            t.position=mark(t.actor_reference==1346?"fredloc":"georgeloc");
            // Keep the owned speeches, cues and visible exit route.
            std::array<std::string,40> commands{};std::size_t n=0;bool conversation=false;
            for(const auto& line:t.commands){
                if(AsciiFold(line).starts_with("turnto "))conversation=true;
                if(conversation&&!line.empty())commands[n++]=line;
            }
            t.commands=std::move(commands);
        }
    }
}
struct ClimbMotion {
    bool active=false;
    std::array<float,3> start{}, corner{}, target{};
};
struct JumpMotion {
    bool active=false;
    float velocity=0,elapsed=0;
    std::array<float,3> safe_origin{};
    float stalled=0;     // seconds the descent has been fully blocked (see Wedged)
    float wedged_for=0;  // seconds wedged without a new jump (see kJumpWedgeReturnSeconds)
    std::array<float,2> air{};  // horizontal velocity in the air (m/s, x/z); kept without input (see kJumpAirAccelMps2)
    bool air_set=false;         // `air` taken from the walk at take-off
    std::array<float,2> base_air{};  // Base.Velocity (x/z, m/s), added to `air` at the first air step
    bool off_rim=false;  // left a ledge end by RimFall: that rim does not take him back
};
// UE1 physFalling lands a pawn whose fall is stopped between two surfaces that
// both face up (the "ditch" rule: processLanded although neither is a floor). Such a pawn stands there:
// it may jump or walk away and loses nothing. A fall held motionless this long is that case.
// retail Harry jump physics. Engine.u ZoneInfo default ZoneGravity (0,0,-512) (no HP map
// overrides it for walking zones), HarryPotter.Harry JumpZ 245 and GroundSpeed 200 (AirControl 0.25 keeps the take-off
// speed, not more): 3.8 m on the flat.
constexpr float kJumpGravityMps2=512.0F*kMetersPerUnrealUnit;
constexpr float kJumpVelocityMps=245.0F*kMetersPerUnrealUnit;
constexpr float kJumpAirSpeedScale=1.0F;
// UE1 physFalling keeps the take-off velocity (no friction in the air) and input only accelerates it by
// AccelRate*AirControl: Harry AccelRate 1024 x AirControl 0.25 = 256 uu/s^2. Letting go of the stick mid-jump does not
// stop Harry in the air (map 3's LoopMover0 board jump needs the full range).
constexpr float kJumpAirAccelMps2=1024.0F*0.25F*kMetersPerUnrealUnit;
constexpr float kJumpAirMaxSpeedMps=200.0F*kMetersPerUnrealUnit;  // GroundSpeed
constexpr float kJumpWedgeSeconds=0.25F;
// Port safety net, not retail: a slot narrower than Harry (Lev2_Fire2 stump B, 0.32 m) can hold him where no jump
// clears its rim. Retail would leave him there for good; after this long held in place he is put back, standing, where
// the jump or the walk off an edge (WalkOffFall) started, with no faint and nothing lost. A start he cannot stand on
// takes the full checkpoint restore instead.
constexpr float kJumpWedgeReturnSeconds=6.0F;
constexpr float kJumpWedgeMovingMetersPerSecond=0.1F;  // faster than this along the crease is walking, not held
constexpr bool Wedged(const JumpMotion& jump){return jump.active&&jump.stalled>=kJumpWedgeSeconds;}
constexpr float kJumpHoverDropMeters=0.25F;  // see StartJump
// The same numbers decide map 16's RectangleWoodTable and the Tut1Fred0 bump.
// Retail: a UE1 pawn is a flat-bottomed cylinder. It stands (PHYS_Walking) on any walkable surface under
// its footprint, also one only its rim covers, and jumps from there on the first press. The port's capsule has a
// round bottom and judges its floor at the axis, so a mantle or a walk can leave it with that rim support under the
// footprint but the axis floor more than 0.08 m below the feet (Lev2_Fire2 stump A lip: feet 0.40, 45 degree face
// within the radius up to 0.56, axis floor 0.29). Such a stance is supported, as in retail.
bool CylinderFootprintSupport(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& p){
    const float feet=p[1]-kPlayerCapsuleHalfHeightMeters,r=kPlayerCapsuleRadiusMeters;
    std::array<std::array<float,2>,13> at{};at[0]={p[0],p[2]};
    for(unsigned i=0;i<12;++i){  // 8 points on the rim, 4 halfway in
        const float angle=i<8?float(i)*kTau/8:float(i-8)*kTau/4+kTau/8,k=i<8?.95F:.5F;
        at[i+1]={p[0]+std::sin(angle)*r*k,p[2]+std::cos(angle)*r*k};}
    for(const auto& t:collision::NearCapsule(triangles,p,r)){
        if(std::abs(t.normal[1])<kWalkableNormalY||t.maximum[1]<feet-.08F||t.minimum[1]>feet+kStageGroundSearchUpMeters||
           p[0]+r<t.minimum[0]||p[0]-r>t.maximum[0]||p[2]+r<t.minimum[2]||p[2]-r>t.maximum[2])continue;
        for(const auto& q:at){float y;
            if(CollisionTriangleHeightAtXZ(t,q[0],q[1],&y)&&y>=feet-.08F&&y<=feet+kStageGroundSearchUpMeters)return true;}
    }
    return false;
}
// base_velocity: the Velocity of the mover Harry stands on (Harry.DoJump `Velocity += Base.Velocity`).
bool StartJump(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& p,JumpMotion& jump,const std::array<float,3>& base_velocity={}){
    if(Wedged(jump)){jump={true,kJumpVelocityMps,0,jump.safe_origin};return true;}  // a wedged pawn has landed
    float floor;
    if(jump.active||!FindCollisionGroundHeight(triangles,p[0],p[2],p[1]-kPlayerCapsuleHalfHeightMeters,&floor))return false;
    const float gap=p[1]-kPlayerCapsuleHalfHeightMeters-floor;
    if(std::abs(gap)<=0.08F||(gap>0.08F&&CylinderFootprintSupport(triangles,p))){jump={true,kJumpVelocityMps+base_velocity[1],0,p};
        jump.base_air={base_velocity[0],base_velocity[2]};return true;}
    // Port fallback, not retail: no UE1 walking pose leaves a gap with nothing under the footprint. Rather
    // than refuse the jump for good, drop onto the floor below; the next press jumps from there.
    if(gap>0.08F&&gap<=kJumpHoverDropMeters){jump={true,0,0,p};return true;}
    return false;
}
#include "quest_wall_crossing.inl"  // no air substep through a wall
// A walk-off fall (no jump pressed) starts at the edge Harry stepped off. WEDGE_RETURN takes him back
// there: the last spot he stood on, on this side of every door and trigger, like the start of a jump.
JumpMotion WalkOffFall(const std::array<float,3>& edge){return {true,0,0,edge};}
// See FallsFromBlockedRim.
constexpr float kRimSquareContact=.6F;  // a contact met more squarely than this stops Harry instead of turning him
constexpr float kRimTrialSeconds=1.F;
constexpr float kRimRetrySeconds=.2F;  // a refused fall is not tried again on every frame of a held push
constexpr float kRimPushSeconds=.25F;  // the rim holds him this long against the stick, so he can still jump off it
// He leaves with the speed of his push, as a jump does: letting the stick go right after the slip changes nothing.
JumpMotion RimFall(const std::array<float,3>& edge,const std::array<float,3>& request,float seconds){
    auto fall=WalkOffFall(edge);fall.off_rim=true;
    if(seconds>.001F){fall.air={request[0]/seconds,request[2]/seconds};fall.air_set=true;}
    return fall;
}
// WEDGE_RETURN puts Harry at the jump or walk-off start only where he can stand (the StartJump stance, no
// wall in the capsule), or at the nearest such spot (WedgeReturnSpot). Anything else takes the full checkpoint restore
// (BeginChallengeDeath) instead.
bool WedgeReturnStandable(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& p){
    float floor;
    if(!FindCollisionGroundHeight(triangles,p[0],p[2],p[1]-kPlayerCapsuleHalfHeightMeters,&floor))return false;
    const float gap=p[1]-kPlayerCapsuleHalfHeightMeters-floor;
    return (std::abs(gap)<=0.08F||(gap>0.08F&&CylinderFootprintSupport(triangles,p)))&&!OverlapsCollisionWall(triangles,p);
}
// `start` itself, or the nearest standable spot within half a metre on the same floor: a lift may have come to where Harry
// jumped (Lev3_Lumos LoopMover0). `fixed`: the triangles that belong to no mover; none of their walls may lie between, and
// the spot is not inside a mover (a line out of a closed body crosses its walls an odd number of times).
bool WedgeReturnSpot(const std::vector<CollisionTriangle>& triangles,std::size_t fixed,const std::array<float,3>& start,std::array<float,3>* spot){
    *spot=start;
    if(WedgeReturnStandable(triangles,start))return true;
    const std::vector<CollisionTriangle> level(triangles.begin(),triangles.begin()+static_cast<std::ptrdiff_t>(std::min(fixed,triangles.size())));
    const float foot=start[1]-kPlayerCapsuleHalfHeightMeters;
    const auto inside_mover=[&](const std::array<float,3>& at){
        const auto odd=[&](const std::array<float,3>& way){const auto end=AddVector(at,way);unsigned walls=0;
            for(std::size_t i=level.size();i<triangles.size();++i)walls+=SegmentCrossesWall({triangles[i]},at,end);
            return walls%2==1;};
        return odd({60.F,0,.37F})&&odd({.37F,0,60.F});
    };
    for(int ring=1;ring<=5;++ring)for(int side=0;side<8;++side){
        const float angle=float(side)*.78539816F,reach=float(ring)*.1F;float floor=0;
        std::array<float,3> at{start[0]+reach*std::cos(angle),start[1],start[2]+reach*std::sin(angle)};
        if(!FindCollisionGroundHeight(triangles,at[0],at[2],foot,&floor)||std::abs(floor-foot)>.08F)continue;
        const std::array<float,3> low{0,.35F-kPlayerCapsuleHalfHeightMeters,0};
        if(SegmentCrossesWall(level,start,at)||SegmentCrossesWall(level,AddVector(start,low),AddVector(at,low)))continue;
        at[1]=floor+kPlayerCapsuleHalfHeightMeters;
        if(WedgeReturnStandable(triangles,at)&&!inside_mover(at)){*spot=at;return true;}
    }
    return false;
}
bool StepJump(const std::vector<CollisionTriangle>& triangles,JumpMotion& jump,const std::array<float,3>& current,
              const std::array<float,3>& request,float seconds,LocomotionMove* output){
    if(!jump.active||!output||!std::isfinite(seconds)||seconds<0)return false;
    *output={};auto p=current;const float dt=std::min(seconds,0.05F);
    {   // air velocity: the walk at take-off, then AirControl (see kJumpAirAccelMps2)
        const std::array<float,2> want{seconds>0?request[0]/seconds:0.F,seconds>0?request[2]/seconds:0.F};
        const float want_speed=std::hypot(want[0],want[1]);
        // A wedged pawn has landed (the ditch rule, see Wedged): it walks, so it moves as the input asks.
        const float air_speed=std::hypot(jump.air[0],jump.air[1]);
        // Input along the flight keeps the speed it asks for (at most GroundSpeed in retail, as the walk it came from).
        const bool along=want_speed>1e-4F&&air_speed>1e-4F&&(want[0]*jump.air[0]+want[1]*jump.air[1])>=.9F*want_speed*air_speed;
        // Along the flight it never goes above the take-off speed or GroundSpeed, and a weaker push does not
        // brake (retail AirControl only adds AccelRate*0.25 along the input; nothing slows a fall but walls).
        const float cap=std::max(kJumpAirMaxSpeedMps*kJumpAirSpeedScale,air_speed);
        if(!jump.air_set||Wedged(jump)){jump.air=want;
            if(!jump.air_set){jump.air[0]+=jump.base_air[0];jump.air[1]+=jump.base_air[1];}  // Base.Velocity
            jump.air_set=true;}
        else if(along){if(want_speed>=air_speed){const float k=std::min(1.F,cap/want_speed);jump.air={want[0]*k,want[1]*k};}}
        else if(want_speed>1e-4F){
            for(unsigned a=0;a<2;++a)jump.air[a]+=want[a]/want_speed*kJumpAirAccelMps2*dt;
            if(const float v=std::hypot(jump.air[0],jump.air[1]);v>cap)for(auto& c:jump.air)c*=cap/v;
        }
    }
    const std::array<float,3> request_air{jump.air[0]*dt,0.F,jump.air[1]*dt};
    // Walking may leave the capsule slightly inside a wall (TryCollisionPosition's
    // contact rule, a mover, a restore). It may leave by any way that is not deeper; refusing every
    // position that still overlaps would freeze the jump until FALL_WATCHDOG.
    WallContact inside;(void)OverlapsCollisionWall(triangles,current,&inside);
    const auto blocked=[&](const std::array<float,3>& at){
        if(inside.depth<=0)return OverlapsCollisionWall(triangles,at);
        WallContact now;return OverlapsCollisionWall(triangles,at,&now)&&now.depth>inside.depth+.00002F;};
    // AActor::physFalling slides along whatever stops a fall. Without it a capsule on a steep face or
    // a small edge just stopped in the air. Down past the overlap, or a small step to its side.
    const auto slide_off=[&](const std::array<float,3>& from,std::array<float,3>& at){
        auto free=at;std::array<float,3> aside{};
        for(int n=0;n<4;++n){
            WallContact hit;if(!OverlapsCollisionWall(triangles,free,&hit))break;
            free=AddVector(free,ScaleVector(hit.out,hit.depth+.0005F));
            if(!n&&!NormalizeVector({hit.out[0],0,hit.out[2]},&aside))aside={};
        }
        if(free[1]<from[1]-.00001F&&std::hypot(free[0]-from[0],free[2]-from[2])<=.03F&&!blocked(free)){at=free;return true;}
        free=AddVector(from,ScaleVector(aside,.012F));
        if(DotVector(aside,aside)<=0||blocked(free))return false;
        at=free;return true;};
    // Landing where walking may stand: at the axis height `floor`, clear at the true contact height.
    // A corner that only grazes the capsule (2 cm) does not hold it above its floor.
    const auto stands=[&](std::array<float,3> at,float floor,float contact){
        WallContact graze;if(!blocked(at)||(OverlapsCollisionWall(triangles,at,&graze)&&graze.depth<=.02F))return true;
        at[1]+=contact-floor;return contact>floor+kGroundContactEpsilonMeters&&!blocked(at);};
    const int steps=std::max(1,static_cast<int>(std::ceil(dt/0.008F)));
    for(int i=0;i<steps&&jump.active;++i){const auto substep_from=p;
        // The round bottom still touches the rim he left (RimFall) for one radius of the drop: resting on it again would
        // only repeat the fall. A floor under the axis always holds him.
        const bool past_rim=jump.off_rim&&!Wedged(jump)&&p[1]>jump.safe_origin[1]-kPlayerCapsuleRadiusMeters;
        const float h=dt/steps;const float dy=jump.velocity*h-0.5F*kJumpGravityMps2*h*h;jump.velocity-=kJumpGravityMps2*h;
        auto next=p;next[1]+=dy;
        if(dy<0){
            const float from=p[1]-kPlayerCapsuleHalfHeightMeters,to=next[1]-kPlayerCapsuleHalfHeightMeters;
            float floor=-std::numeric_limits<float>::infinity();
            for(const auto& t:collision::NearPoint(triangles,p[0],p[2])){float y;
                if(std::abs(t.normal[1])>=kWalkableNormalY&&CollisionTriangleHeightAtXZ(t,p[0],p[2],&y)&&
                   y<=from+0.005F&&y>=to-0.005F)floor=std::max(floor,y);}
            if(std::isfinite(floor)){next[1]=floor+kPlayerCapsuleHalfHeightMeters;jump.active=false;jump.velocity=0;++output->grounded_substeps;}
        }
        if(blocked(next)){
            // A straight drop beside a tread meets its riser before the
            // axis meets a floor. Rest on that tread instead of hanging until FALL_WATCHDOG.
            float floor,contact=-std::numeric_limits<float>::infinity();const float foot=p[1]-kPlayerCapsuleHalfHeightMeters;auto rest=p;
            if(dy<0&&!past_rim&&FindCollisionGroundHeight(triangles,p[0],p[2],foot,&floor,kStageGroundSearchUpMeters,&contact)&&floor>=foot-.05F&&floor<=foot+.16F&&
               (rest[1]=floor+kPlayerCapsuleHalfHeightMeters,stands(rest,floor,contact))){
                next=rest;jump.active=false;++output->grounded_substeps;
            }else if(!jump.active||dy>=0||!slide_off(p,next))next=p;
            jump.velocity=std::clamp(jump.velocity,next==p?-1.5F:-6.0F,0.0F);++output->blocked_substeps;
        }
        // A descent that cannot move at all is wedged (Wedged); any drop resumes the fall.
        if(jump.active&&dy<0)jump.stalled=next[1]<p[1]-.0005F?0.F:jump.stalled+h;
        p=next;const auto before=p;
        for(unsigned axis:{0U,2U}){next=p;next[axis]+=request_air[axis]*kJumpAirSpeedScale/steps;
            if(!blocked(next))p=next;
            else{
                // Capsule contact with a landing lip can precede center-point
                // floor contact. Resolve a small step while descending.
                float floor,contact=-std::numeric_limits<float>::infinity();const float foot=next[1]-kPlayerCapsuleHalfHeightMeters;
                if(jump.velocity<=0&&!past_rim&&FindCollisionGroundHeight(triangles,next[0],next[2],foot,&floor,kStageGroundSearchUpMeters,&contact)&&
                   floor>=foot&&floor-foot<=0.16F){
                    next[1]=floor+kPlayerCapsuleHalfHeightMeters;
                    if(stands(next,floor,contact)){
                        p=next;jump.active=false;jump.velocity=0;++output->grounded_substeps;continue;
                    }
                }
                ++output->blocked_substeps;
            }}
        // Both single-axis steps refused: slide the air step along the deepest contact instead (UE1 MoveActor
        // slides along what it hits). Between two faces at a slant each axis alone goes a little deeper, so a wedged pawn
        // could not leave in any direction. Never deeper than it already is.
        if(jump.active&&p==before&&std::hypot(request_air[0],request_air[2])>1e-6F){
            WallContact hit;std::array<float,3> step{request_air[0]*kJumpAirSpeedScale/steps,0,request_air[2]*kJumpAirSpeedScale/steps},n{};
            if(OverlapsCollisionWall(triangles,p,&hit)&&NormalizeVector({hit.out[0],0,hit.out[2]},&n)){
                if(const float into=DotVector(step,n);into<0)step=AddVector(step,ScaleVector(n,-into));
                next=AddVector(p,step);WallContact now;
                if(!OverlapsCollisionWall(triangles,next,&now)||now.depth<=hit.depth+.00002F)p=next;
            }
        }
        if(KeepCentreOutOfWalls(triangles,substep_from,p))++output->blocked_substeps;
        if(float through;jump.active&&FootThroughFloor(triangles,substep_from,p,&through)){  // land on it instead
            p[1]=through+kPlayerCapsuleHalfHeightMeters;jump.active=false;jump.velocity=0;++output->grounded_substeps;}
    }
    // A wedged pawn stands: its time in the air (FALL_WATCHDOG) starts again when it drops. WEDGE_RETURN
    // counts only time held in place: walking along the crease is standing in a ditch, which retail allows for good.
    const bool moving=dt>0&&std::hypot(p[0]-current[0],p[2]-current[2])>kJumpWedgeMovingMetersPerSecond*dt;
    jump.elapsed=Wedged(jump)?0.F:jump.elapsed+dt;jump.wedged_for=Wedged(jump)&&!moving?jump.wedged_for+dt:0.F;
    output->displacement=SubtractVector(p,current);return true;
}
// A walk refused while Harry leaves a ledge: only its rim still holds the round bottom (no floor at the axis within 8 cm of
// the feet) and the next step has no floor, or a lower one. Something beside or above him (the flared top of the
// Lev4_Sneak2 pillar at Mover 6481) touches him there, so the walk-off rule, which wants a clear step, never fires and he
// hung in the air until he walked back. Retail slides along such a contact, leaves the rim and falls. He falls where he
// stands; StepJump slides him past the contact. Walking square into a wall across a gap is not that case: retail stops
// him there, still on the ledge. Nor is a gap he does not fit through: the fall is tried first (`seconds` a step) and has
// to land or drop him his whole height.
bool FallsFromBlockedRim(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& p,
                         const std::array<float,3>& request,const LocomotionMove& move,float seconds){
    const float asked=std::hypot(request[0],request[2]);
    if(!(seconds>.001F)||asked<=.0001F||!move.blocked_substeps||std::hypot(move.displacement[0],move.displacement[2])>=asked*.1F)return false;
    const float feet=p[1]-kPlayerCapsuleHalfHeightMeters;float floor;
    std::vector<CollisionTriangle> around;  // all the trial fall can touch
    for(const auto& t:collision::NearCapsule(triangles,p,3)){
        if(t.maximum[0]<p[0]-3||t.minimum[0]>p[0]+3||t.maximum[2]<p[2]-3||t.minimum[2]>p[2]+3||t.maximum[1]<p[1]-4||t.minimum[1]>p[1]+2)continue;
        if(std::abs(t.normal[1])>=kWalkableNormalY&&CollisionTriangleHeightAtXZ(t,p[0],p[2],&floor)&&std::abs(floor-feet)<=.08F)return false;
        around.push_back(t);
    }
    const auto next=AddVector(p,{request[0],0,request[2]});
    if(FindCollisionGroundHeight(around,next[0],next[2],feet,&floor)&&floor>=feet-.01F)return false;
    WallContact hit;std::array<float,3> n{};
    if(OverlapsCollisionWall(around,next,&hit)&&NormalizeVector({hit.out[0],0,hit.out[2]},&n)&&
       DotVector(request,n)<-kRimSquareContact*asked)return false;
    auto trial=RimFall(p,request,seconds);auto at=p;
    for(float t=0;t<kRimTrialSeconds;t+=std::min(seconds,.05F)){
        LocomotionMove m;if(!StepJump(around,trial,at,request,seconds,&m))return false;
        at=AddVector(at,m.displacement);
        if(trial.stalled>=kJumpWedgeSeconds)return false;  // wedged, or put back on the rim after it
        if(!trial.active||at[1]<p[1]-2*kPlayerCapsuleHalfHeightMeters)return true;
    }
    return false;
}
std::array<float,3> SafeCheckpointHead(const std::array<float,3>& head,const ClimbMotion& climb,const JumpMotion& jump){
    if(!climb.active&&!jump.active)return head;
    auto safe=climb.active?climb.start:jump.safe_origin;safe[1]+=kPlayerEyeHeightMeters;return safe;
}
bool ClearCapsuleSegment(const std::vector<CollisionTriangle>& triangles,
                         const std::array<float,3>& a,const std::array<float,3>& b){
    const auto d=SubtractVector(b,a);const float length=std::sqrt(DotVector(d,d));
    const auto steps=std::max(1,static_cast<int>(std::ceil(length/0.04F)));
    for(int i=0;i<=steps;++i)
        if(OverlapsCollisionWall(triangles,AddVector(a,ScaleVector(d,float(i)/steps))))return false;
    return true;
}
// A capsule that already touches the wall it climbs (a landing may leave it up to 2 cm in, see StepJump's
// `stands`) may leave along that wall: points no deeper than the start count as clear. UE1 APawn::Mount starts from
// contact with the wall; a strict test refused every mantle from there (the log ditch of map 11: stuck against a
// 1.92 m lip).
bool ClearCapsuleSegmentFromContact(const std::vector<CollisionTriangle>& triangles,
                                    const std::array<float,3>& a,const std::array<float,3>& b){
    WallContact start;
    if(!OverlapsCollisionWall(triangles,a,&start))return ClearCapsuleSegment(triangles,a,b);
    if(start.depth>.02F)return false;
    const auto d=SubtractVector(b,a);const float length=std::sqrt(DotVector(d,d));
    const auto steps=std::max(1,static_cast<int>(std::ceil(length/0.04F)));
    for(int i=1;i<=steps;++i){WallContact now;
        if(OverlapsCollisionWall(triangles,AddVector(a,ScaleVector(d,float(i)/steps)),&now)&&now.depth>start.depth+.0005F)return false;}
    return true;
}
// Engine.dll APawn::Mount: only a BSP surface (world or mover brush) with
// PolyFlags 0x1000 and a normal z of -0.1..0.7 can be mounted, and by at most
// HarryPotter.Harry MaxMountHeight 96.5 uu. Every other wall just stops the pawn.
constexpr std::uint32_t kPolyMountable=0x00001000U;
constexpr float kMaxMountHeightMeters=96.5F*0.02F;
// True when the way from `current` to `landing` (horizontal) crosses one of `walls` between foot and top.
bool CrossesMountWall(const std::vector<CollisionTriangle>& walls,const std::array<float,3>& current,
                      const std::array<float,3>& dir,float distance,float foot,float top){
    for(const auto& t:walls){
        if(t.minimum[1]>top-.02F||t.maximum[1]<foot+.02F)continue;
        // Cut the triangle with the vertical plane of the move.
        std::array<float,3> side{},along{};
        for(unsigned k=0;k<3;++k){const float x=t.vertices[k][0]-current[0],z=t.vertices[k][2]-current[2];
            side[k]=x*dir[2]-z*dir[0];along[k]=x*dir[0]+z*dir[2];}
        float near_s=1e9F,far_s=-1e9F,low=1e9F,high=-1e9F;
        for(unsigned k=0;k<3;++k){const unsigned n=(k+1)%3;
            if((side[k]<0)==(side[n]<0))continue;
            const float u=side[k]/(side[k]-side[n]),s=along[k]+u*(along[n]-along[k]),
                y=t.vertices[k][1]+u*(t.vertices[n][1]-t.vertices[k][1]);
            near_s=std::min(near_s,s);far_s=std::max(far_s,s);low=std::min(low,y);high=std::max(high,y);}
        if(far_s>=-.02F&&near_s<=distance+.02F&&high>foot+.02F&&low<top-.02F)return true;
    }
    return false;
}
// `mountable` holds the flagged walls near the player; without it every ledge counts (CPU probes only).
bool BeginClimb(const std::vector<CollisionTriangle>& triangles,
                const std::array<float,3>& current,const std::array<float,3>& request,ClimbMotion* climb,float minimum_rise=.34F,
                const std::vector<CollisionTriangle>* mountable=nullptr,bool from_contact=false){
    if(mountable&&mountable->empty())return false;
    const float maximum_rise=mountable?kMaxMountHeightMeters+.02F:2.8F;
    const float length=std::hypot(request[0],request[2]);if(!climb||length<0.00001F)return false;
    const std::array<float,3> dir{request[0]/length,0,request[2]/length};
    const float foot=current[1]-kPlayerCapsuleHalfHeightMeters;
    // Reach a nearby ledge, never the top of a distant wall. Both legs of the
    // mantle are swept with the same capsule used by ordinary locomotion.
    for(float distance=0.45F;distance<=0.76F;distance+=0.10F){
        auto landing=AddVector(current,ScaleVector(dir,distance));
        std::vector<float> tops;
        for(const auto& t:collision::NearPoint(triangles,landing[0],landing[2])){float y;
            if(std::abs(t.normal[1])>=kWalkableNormalY &&
               CollisionTriangleHeightAtXZ(t,landing[0],landing[2],&y) &&
               y>foot+minimum_rise && y<=foot+maximum_rise)tops.push_back(y);
        }
        std::ranges::sort(tops);
        tops.erase(std::unique(tops.begin(),tops.end()),tops.end());
        // A thick platform exposes both its underside and its top. A blocked
        // lower candidate must not hide the reachable upper landing.
        for(const float top:tops){
            if(mountable&&!CrossesMountWall(*mountable,current,dir,distance,foot,top))continue;
            landing[1]=top+kPlayerCapsuleHalfHeightMeters;
            auto corner=current;corner[1]=landing[1];
            // from_contact: the walking mantle may start from wall contact (see ClearCapsuleSegmentFromContact).
            if(!(from_contact?ClearCapsuleSegmentFromContact(triangles,current,corner):ClearCapsuleSegment(triangles,current,corner))||
               !ClearCapsuleSegment(triangles,corner,landing))continue;
            *climb={true,current,corner,landing};return true;
        }
    }
    return false;
}
bool StepClimb(const std::vector<CollisionTriangle>& triangles,ClimbMotion& climb,
               const std::array<float,3>& current,float distance,LocomotionMove* output){
    if(!climb.active||!output)return false;
    auto p=current;float budget=std::clamp(distance,0.0F,0.08F);
    for(const auto& goal:{climb.corner,climb.target}){
        if(goal==climb.corner && p[1]>=goal[1]-0.0001F)continue;
        const auto delta=SubtractVector(goal,p);const float len=std::sqrt(DotVector(delta,delta));
        if(len<0.0001F)continue;
        const float used=std::min(len,budget);auto next=AddVector(p,ScaleVector(delta,used/len));
        if(!ClearCapsuleSegmentFromContact(triangles,p,next)){climb.active=false;return false;}
        p=next;budget-=used;if(budget<=0)break;
    }
    *output={};output->displacement=SubtractVector(p,current);
    const auto remaining=SubtractVector(p,climb.target);
    if(DotVector(remaining,remaining)<0.000001F)climb.active=false;
    return true;
}

float CharacterCollisionPenalty(
    const std::vector<CharacterDraw>& characters,
    const QuestSpellTargets& spell_targets,
    const std::array<float, 3>& center) {
    float penalty = 0.0F;
    for (std::size_t index = 0; index < characters.size(); ++index) {
        const auto& character = characters[index];
        if (character.child_template || !character.enabled || character.collision_disabled) continue;
        if (character.player||character.flying||character.actor_reference==kHarryActorReference||character.actor_reference==2968||character.actor_reference==3148) continue;
        const auto reaction = spell_targets.ReactionOffset(index);
        const float minimum_y = character.collision_min_y + reaction[1] +
                                character.cutscene_offset[1];
        const float maximum_y = character.collision_max_y + reaction[1] +
                                character.cutscene_offset[1];
        if (center[1] + kPlayerCapsuleHalfHeightMeters < minimum_y ||
            center[1] - kPlayerCapsuleHalfHeightMeters > maximum_y) {
            continue;
        }
        const float dx = center[0] -
                         (character.collision_center[0] + reaction[0] +
                          character.cutscene_offset[0]);
        const float dz = center[2] -
                         (character.collision_center[2] + reaction[2] +
                          character.cutscene_offset[2]);
        const float distance = std::sqrt(dx * dx + dz * dz);
        const float required =
            kPlayerCapsuleRadiusMeters + character.collision_radius;
        penalty += std::max(0.0F, required - distance);
    }
    return penalty;
}

void ResolveCharacterMovement(
    const std::vector<CharacterDraw>& characters,
    const QuestSpellTargets& spell_targets,
    const std::array<float, 3>& capsule_center,
    LocomotionMove* const move) {
    if (move == nullptr || characters.empty()) return;
    constexpr float kPenaltyEpsilon = 0.002F;
    const float current_penalty = CharacterCollisionPenalty(
        characters, spell_targets, capsule_center);
    const auto requested_position =
        AddVector(capsule_center, move->displacement);
    const float requested_penalty = CharacterCollisionPenalty(
        characters, spell_targets, requested_position);
    if (requested_penalty <= current_penalty + kPenaltyEpsilon) return;

    std::array<LocomotionMove, 2> slides{*move, *move};
    slides[0].displacement[2] = 0.0F;
    slides[1].displacement[0] = 0.0F;
    const std::array<float, 2> penalties{
        CharacterCollisionPenalty(
            characters, spell_targets,
            AddVector(capsule_center, slides[0].displacement)),
        CharacterCollisionPenalty(
            characters, spell_targets,
            AddVector(capsule_center, slides[1].displacement))};
    std::size_t best = penalties[0] <= penalties[1] ? 0U : 1U;
    if (penalties[best] <= current_penalty + kPenaltyEpsilon) {
        *move = slides[best];
    } else {
        move->displacement[0] = 0.0F;
        move->displacement[2] = 0.0F;
    }
    ++move->blocked_substeps;
}

template <std::size_t Capacity>
bool FixedString(const char (&source)[Capacity], std::string* const output) {
    if (output == nullptr) return false;
    const auto terminator = std::find(source, source + Capacity, '\0');
    if (terminator == source + Capacity) return false;
    output->assign(source, terminator);
    return true;
}

bool LoadCharacterMesh(const std::string& package,
                       const std::int32_t mesh_reference,
                       const std::uint32_t layer_base,
                       LoadedCharacterMesh* const output,
                       const bool mesh_only=false) { // mesh_only: QuidGoal hoops
    if (output == nullptr || package.empty() || mesh_reference <= 0) {
        return false;
    }
    hpvr_hp1_skeletal_mesh_report query{};
    const std::uint32_t query_status = hpvr_hp1_load_skeletal_mesh_utf8(
        package.c_str(), mesh_reference, kMetersPerUnrealUnit, nullptr, 0,
        nullptr, 0, &query);
    if (query_status != HPVR_HP1_PROFILE_BUFFER_TOO_SMALL ||
        query.status != query_status ||
        query.abi_version != HPVR_HP1_SKELETAL_MESH_ABI_VERSION ||
        query.required_vertex_count == 0 ||
        query.required_vertex_count % 3 != 0 ||
        query.required_texture_bytes == 0 || query.point_count == 0 ||
        query.texture_layer_width != HPVR_HP1_SKELETAL_TEXTURE_SIZE ||
        query.texture_layer_height != HPVR_HP1_SKELETAL_TEXTURE_SIZE ||
        query.texture_layer_count == 0) {
        HPVR_LOGE(
            "[hpvr.quest.characters.mesh] status=QUERY_REJECTED package=%s "
            "mesh_ref=%d result=%u report=%u vertices=%u layers=%u error=%s",
            package.c_str(), mesh_reference, query_status, query.status,
            query.required_vertex_count, query.texture_layer_count,
            query.error);
        return false;
    }
    output->vertices.assign(query.required_vertex_count, {});
    output->textures.assign(query.required_texture_bytes, 0);
    hpvr_hp1_skeletal_mesh_report loaded{};
    const std::uint32_t load_status = hpvr_hp1_load_skeletal_mesh_utf8(
        package.c_str(), mesh_reference, kMetersPerUnrealUnit,
        output->vertices.data(),
        static_cast<std::uint32_t>(output->vertices.size()),
        output->textures.data(),
        static_cast<std::uint32_t>(output->textures.size()), &loaded);
    if (load_status != HPVR_HP1_PROFILE_OK || loaded.status != load_status ||
        loaded.abi_version != HPVR_HP1_SKELETAL_MESH_ABI_VERSION ||
        loaded.written_vertex_count != output->vertices.size() ||
        loaded.written_texture_bytes != output->textures.size() ||
        loaded.point_count != query.point_count ||
        loaded.texture_layer_count != query.texture_layer_count) {
        HPVR_LOGE(
            "[hpvr.quest.characters.mesh] status=LOAD_REJECTED package=%s "
            "mesh_ref=%d result=%u report=%u error=%s",
            package.c_str(), mesh_reference, load_status, loaded.status,
            loaded.error);
        return false;
    }
    // The QuidGoal mesh's bone is named differently from its
    // animation's, so the C animation query rejects it; the caller poses it.
    if(mesh_only){output->report=loaded;output->layer_base=layer_base;return true;}

    hpvr_hp1_skeletal_animation_report animation_query{};
    const std::uint32_t animation_query_status =
        hpvr_hp1_load_skeletal_animation_utf8(
            package.c_str(), mesh_reference, kMetersPerUnrealUnit,
            kCharacterAnimationFrameCount, nullptr, 0, &animation_query);
    if (animation_query_status != HPVR_HP1_PROFILE_BUFFER_TOO_SMALL ||
        animation_query.status != animation_query_status ||
        animation_query.abi_version !=
            HPVR_HP1_SKELETAL_ANIMATION_ABI_VERSION ||
        animation_query.frame_count != kCharacterAnimationFrameCount ||
        animation_query.point_count != loaded.point_count ||
        animation_query.required_position_count !=
            loaded.point_count * kCharacterAnimationFrameCount) {
        HPVR_LOGE(
            "[hpvr.quest.characters.animation] status=QUERY_REJECTED "
            "package=%s mesh_ref=%d result=%u report=%u points=%u error=%s",
            package.c_str(), mesh_reference, animation_query_status,
            animation_query.status, animation_query.point_count,
            animation_query.error);
        return false;
    }
    output->frames.assign(animation_query.required_position_count, {});
    hpvr_hp1_skeletal_animation_report animation_loaded{};
    const std::uint32_t animation_status =
        hpvr_hp1_load_skeletal_animation_utf8(
            package.c_str(), mesh_reference, kMetersPerUnrealUnit,
            kCharacterAnimationFrameCount, output->frames.data(),
            static_cast<std::uint32_t>(output->frames.size()),
            &animation_loaded);
    if (animation_status != HPVR_HP1_PROFILE_OK ||
        animation_loaded.status != animation_status ||
        animation_loaded.written_position_count != output->frames.size() ||
        animation_loaded.point_count != loaded.point_count ||
        animation_loaded.frame_count != kCharacterAnimationFrameCount ||
        !std::isfinite(animation_loaded.duration_seconds) ||
        animation_loaded.duration_seconds <= 0.0F) {
        HPVR_LOGE(
            "[hpvr.quest.characters.animation] status=LOAD_REJECTED "
            "package=%s mesh_ref=%d result=%u report=%u error=%s",
            package.c_str(), mesh_reference, animation_status,
            animation_loaded.status, animation_loaded.error);
        return false;
    }
    output->report = loaded;
    output->animation_report = animation_loaded;
    output->layer_base = layer_base;
    HPVR_LOGI(
        "[hpvr.quest.characters.mesh] status=READY package=%s mesh_ref=%d "
        "vertices=%zu layers=%u layer_base=%u idle=%s frames=%u "
        "source_duration_s=%.3f",
        package.c_str(), mesh_reference, output->vertices.size(),
        loaded.texture_layer_count, layer_base,
        animation_loaded.sequence_name, animation_loaded.frame_count,
        animation_loaded.duration_seconds);
    return true;
}

// Mesh.Origin / Mesh.Scale / Mesh.RotOrigin: a mesh is drawn with its Origin on Location.
bool MeshFrameOf(const wand::Hp1SkeletalMeshCensus& census,authored_pose::MeshFrame* frame){
    const auto& o=census.mesh_origin;const auto& s=census.mesh_scale;
    const auto result=authored_pose::MakeMeshFrame({o.x,o.y,o.z},{s.x,s.y,s.z},kMetersPerUnrealUnit,census.rotation_origin);
    if(census.status!=wand::Hp1ProfileStatus::ok||
       !std::ranges::all_of(result.pivot,[](float v){return std::isfinite(v)&&std::abs(v)<100;})||
       !std::ranges::all_of(result.scale,[](float v){return std::isfinite(v)&&v>0&&v<100;}))return false;
    *frame=result;return true;
}

bool LoadStaticMesh(const std::string& package,
                    const std::int32_t mesh_reference,
                    const std::uint32_t layer_base,
                    LoadedStaticMesh* const output) {
    if (output == nullptr || package.empty() || mesh_reference <= 0) {
        return false;
    }
    hpvr_hp1_skeletal_mesh_report query{};
    const std::uint32_t query_status = hpvr_hp1_load_skeletal_mesh_utf8(
        package.c_str(), mesh_reference, kMetersPerUnrealUnit, nullptr, 0,
        nullptr, 0, &query);
    if (query_status != HPVR_HP1_PROFILE_BUFFER_TOO_SMALL ||
        query.status != query_status || query.required_vertex_count == 0 ||
        query.required_texture_bytes == 0 ||
        query.texture_layer_width != 256 || query.texture_layer_height != 256) {
        HPVR_LOGE("[hpvr.quest.fixtures.mesh] status=QUERY_REJECTED "
                  "mesh_ref=%d result=%u error=%s",
                  mesh_reference, query_status, query.error);
        return false;
    }
    output->vertices.resize(query.required_vertex_count);
    output->textures.resize(query.required_texture_bytes);
    hpvr_hp1_skeletal_mesh_report loaded{};
    const std::uint32_t status = hpvr_hp1_load_skeletal_mesh_utf8(
        package.c_str(), mesh_reference, kMetersPerUnrealUnit,
        output->vertices.data(),
        static_cast<std::uint32_t>(output->vertices.size()),
        output->textures.data(),
        static_cast<std::uint32_t>(output->textures.size()), &loaded);
    if (status != HPVR_HP1_PROFILE_OK || loaded.status != status ||
        loaded.written_vertex_count != output->vertices.size() ||
        loaded.written_texture_bytes != output->textures.size()) {
        HPVR_LOGE("[hpvr.quest.fixtures.mesh] status=LOAD_REJECTED "
                  "mesh_ref=%d result=%u error=%s",
                  mesh_reference, status, loaded.error);
        return false;
    }
    output->report = loaded;
    output->layer_base = layer_base;
    if (!MeshFrameOf(wand::inspect_hp1_skeletal_mesh_census(package, mesh_reference), &output->frame)) {
        HPVR_LOGE("[hpvr.quest.fixtures.mesh] status=FRAME_REJECTED mesh_ref=%d", mesh_reference);
        return false;
    }
    return true;
}

bool ApplyMaskedPropStyle(const wand::Hp1CharacterActor& actor,LoadedStaticMesh& mesh){
    if(actor.render_style!=2)return true;
    const auto census=wand::inspect_hp1_skeletal_mesh_census(actor.mesh_package,actor.mesh_reference);
    if(census.status!=wand::Hp1ProfileStatus::ok||census.material_texture_indices.size()!=mesh.report.texture_layer_count)return false;
    constexpr std::size_t size=HPVR_HP1_SKELETAL_TEXTURE_SIZE;
    for(std::size_t layer=0;layer<census.material_texture_indices.size();++layer){
        const auto slot=census.material_texture_indices[layer];
        if(slot<0||std::size_t(slot)>=census.texture_references.size())return false;
        auto package=actor.mesh_package;auto reference=census.texture_references[slot];
        // A None slot draws the first local texture, as hpvr_hp1_load_skeletal_mesh_utf8 does.
        if(reference==0)for(const auto candidate:census.texture_references)if(candidate>0){reference=candidate;break;}
        for(const auto& skin:actor.skins)if(skin.material_slot==layer){package=skin.package;reference=skin.reference;}
        const auto texture=wand::load_hp1_p8_texture(package,reference,true);
        if(texture.status!=wand::Hp1ProfileStatus::ok||texture.mips.empty())return false;
        const auto& mip=texture.mips.front();
        for(std::size_t y=0;y<size;++y)for(std::size_t x=0;x<size;++x){
            const auto source=((y*mip.height/size)*mip.width+x*mip.width/size)*4;
            const auto target=(layer*size*size+y*size+x)*4;
            std::copy_n(texture.rgba8.begin()+source,4,mesh.textures.begin()+target);
        }
    }
    // Masking is actor state as well as a mesh-material flag in the original.
    for(auto& vertex:mesh.vertices)vertex.polygon_flags|=2U;
    return true;
}

bool PoseStaticMesh(const std::filesystem::path& package,std::int32_t reference,
                    std::string_view clip,LoadedStaticMesh& mesh){
    const auto skin=wand::load_hp1_skeletal_skin(package,reference);
    if(skin.status!=wand::Hp1ProfileStatus::ok)return false;
    const auto animation=wand::load_hp1_animation(package,skin.census.animation_reference);
    if(animation.status!=wand::Hp1ProfileStatus::ok)return false;
    const auto sequence=std::ranges::find_if(animation.sequences,[&](const auto& s){return AsciiFold(s.name)==clip;});
    if(sequence==animation.sequences.end())return false;
    const auto pose=wand::sample_hp1_skeletal_animation(skin,animation,
        static_cast<std::size_t>(sequence-animation.sequences.begin()),0);
    if(pose.status!=wand::Hp1ProfileStatus::ok)return false;
    for(unsigned axis=0;axis<3;++axis){mesh.report.bounds_min_m[axis]=1e9F;mesh.report.bounds_max_m[axis]=-1e9F;}
    for(auto& vertex:mesh.vertices){
        if(vertex.point_index>=pose.points.size())return false;
        const auto& point=pose.points[vertex.point_index];
        const std::array<float,3> p{point.y*kMetersPerUnrealUnit,point.z*kMetersPerUnrealUnit,point.x*kMetersPerUnrealUnit};
        for(unsigned axis=0;axis<3;++axis){
            vertex.position_m[axis]=p[axis];
            mesh.report.bounds_min_m[axis]=std::min(mesh.report.bounds_min_m[axis],p[axis]);
            mesh.report.bounds_max_m[axis]=std::max(mesh.report.bounds_max_m[axis],p[axis]);
        }
    }
    return true;
}

struct BeanDraw {
    std::int32_t actor_reference=0;
    std::uint32_t first=0,count=0;
    std::array<float,3> position{};
    unsigned kind=0; // 0 bean, 1 chocolate frog, 2 first wizard card.
    unsigned frames=1;
    float duration=1,yaw=0;
    std::int32_t source_actor=0; // Persisted pot activation controls spawned rewards.
    std::array<float,3> emission{};
    float emission_time=1;
    std::array<std::array<float,3>,17> emission_path{};
    unsigned emission_points=0; // Runtime sweep path, never part of cooked geometry.
    float emission_seconds=1; // runtime: the retail SpawnThingy flight time (quest_spawned_pickup_throw.inl), else 1 s.
    std::array<float,3> attachment_offset{};
    unsigned card_id=0; // Resolved from owned actor metadata, not stored in the geometry cache.
    float card_min_y=0,card_floor=-std::numeric_limits<float>::infinity();
    float reach=.85F,reach_height=.9F; // touch distance, metres; BindPickupReach, not cooked.
    // The cooked emission and landing. A release overwrites both with the path it flew, so every release and every
    // restore starts from these again, never from the last landing.
    std::array<float,3> spawn_emission{},spawn_position{};bool spawn_known=false;
    void ToSpawn(){
        if(!spawn_known){spawn_emission=emission;spawn_position=position;spawn_known=true;}
        emission=spawn_emission;position=spawn_position;emission_points=0;
    }
};
bool RestoreCardGroundClearance(const std::vector<GpuVertex>& vertices,std::vector<BeanDraw>& pickups,
                                const std::vector<CollisionTriangle>& collision){
    for(auto& card:pickups)if(card.kind==2||card.kind==4){
        if(!card.count||!card.frames||card.first>vertices.size()||
           card.frames>(vertices.size()-card.first)/card.count)return false;
        card.card_min_y=std::numeric_limits<float>::infinity();
        const auto end=card.first+static_cast<std::size_t>(card.count)*card.frames;
        for(std::size_t i=card.first;i<end;++i){
            if(!std::isfinite(vertices[i].position[1]))return false;
            card.card_min_y=std::min(card.card_min_y,vertices[i].position[1]);
        }
        float floor;
        if(FindPropGroundBelow(collision,card.position,&floor))card.card_floor=floor;
    }
    return true;
}
float CardRenderHeight(const BeanDraw& card,float origin_y,float scale){
    return std::max(origin_y,card.card_floor+.12F-scale*card.card_min_y);
}

// Star.Touch: a star placed with its own cylinder is taken at that size plus Harry's
// (Star1 of Lev2_Inc_B: 125 uu). Every other pickup keeps the common touch distance.
void BindPickupReach(const wand::Hp1ActorVisualCensus& census,std::vector<BeanDraw>& pickups){
    constexpr float harry_radius=15,harry_height=42,actor_height=22;
    for(auto& pickup:pickups)if(pickup.kind==3){
        const auto actor=std::ranges::find(census.actors,pickup.actor_reference,&wand::Hp1ActorVisual::actor_reference);
        if(actor==census.actors.end()||!actor->collision_radius_serialized)continue;
        const float height=actor->collision_height_serialized?actor->collision_height:actor_height;
        if(!std::isfinite(actor->collision_radius)||actor->collision_radius>1024||!std::isfinite(height)||height>1024)continue;
        pickup.reach=std::max(pickup.reach,(actor->collision_radius+harry_radius)*kMetersPerUnrealUnit);
        pickup.reach_height=std::max(pickup.reach_height,(height+harry_height)*kMetersPerUnrealUnit);
    }
}
bool RestorePickupCardIds(const wand::Hp1ActorVisualCensus& census,std::vector<BeanDraw>& pickups){
    if(census.status!=wand::Hp1ProfileStatus::ok)return false;
    std::vector<unsigned> ids(pickups.size());
    // Every HProps.WC* class resolves through the card database.
    const auto class_id=[](const std::string& name){return cards::CardIdForClass(AsciiFold(name));};
    for(std::size_t i=0;i<pickups.size();++i){
        const auto& pickup=pickups[i];
        if(pickup.kind!=4)continue;
        for(const auto& actor:census.actors){
            if(actor.actor_reference==pickup.actor_reference)ids[i]=class_id(actor.qualified_class_name);
            if(actor.actor_reference!=pickup.source_actor)continue;
            for(const auto& property:actor.serialized_properties){
                const auto key=AsciiFold(property.name);
                const auto index=static_cast<unsigned>(std::max<std::int64_t>(0,property.array_index));
                const bool chest_reward=key=="ejectedobjects"&&
                    chest::RewardActor(actor.actor_reference,index)==pickup.actor_reference;
                const bool spawned=key=="spawnclass"&&0x30000000+actor.actor_reference==pickup.actor_reference;
                if((chest_reward||spawned)&&!property.object_path.empty())
                    ids[i]=class_id("hprops."+property.object_path.back());
            }
        }
        if(!ids[i]||!campaign::CardMask(ids[i]))return false;
    }
    for(std::size_t i=0;i<pickups.size();++i)pickups[i].card_id=ids[i];
    return true;
}

std::array<float,3> BeanWorldPosition(const BeanDraw& bean){
    if(!bean.source_actor)return AddVector(bean.position,bean.attachment_offset);
    const float t=std::clamp(bean.emission_time,0.0F,1.0F);
    if(bean.emission_points>1&&bean.emission_points<=bean.emission_path.size()){
        const float sample=t*float(bean.emission_points-1);
        const auto index=std::min(bean.emission_points-2,static_cast<unsigned>(sample));
        return AddVector(bean.emission_path[index],ScaleVector(
            SubtractVector(bean.emission_path[index+1],bean.emission_path[index]),sample-float(index)));
    }
    auto p=AddVector(bean.emission,ScaleVector(SubtractVector(bean.position,bean.emission),t));
    p[1]+=.6F*4*t*(1-t);
    return p;
}

struct CardPickupEffect {
    std::int32_t actor=0;
    float elapsed=0,duration=1;
    float initial_angle=0;
    bool active()const{return actor!=0&&elapsed<duration;}
    void Advance(float dt){if(active())elapsed=std::min(duration,elapsed+std::max(0.0F,dt));}
    float scale()const{
        const float t=std::clamp(elapsed/duration,0.0F,1.0F);
        // Grow visibly, then collapse to zero instead of popping out of view.
        return t<.7F?1.0F+2.0F*(t/.7F):3.0F*(1.0F-t)/.3F;
    }
    float angle()const{return initial_angle+elapsed*kTau*2.0F;}
};
struct PickupFlight {
    std::int32_t actor=0;
    std::uint32_t first=0,count=0;
    std::array<float,3> origin{};
    unsigned kind=0;
    float elapsed=0,duration=.25F,angle=0;
};
// The retail chest rule: an instance EjectedObjects entry replaces the class-default
// slot, and ChocolateFrog entries spawn frogs. bronzechest.generateobject
// has one rule on every map, so every castle-rewards row takes it (rows 5, 11, 22, 24 and 28 differ).
constexpr bool ChestInstanceSlotsReplaceDefaults(unsigned id){return HasCastleRewards(id);}
#include "quest_objects_scene.inl"
// Generic-cast maps keep a frog with no floor in reach at its authored spot.
bool PlaceChocolateFrog(BeanDraw& pickup,const wand::Hp1ActorVisual& actor,const std::array<float,3>& position,float yaw,
    const std::vector<CollisionTriangle>* ground,bool floorless_allowed){
    pickup.position=position;
    if(ground&&actor.actor_reference!=random_frogs::kModel){float floor;if(FindPropGroundBelow(*ground,pickup.position,&floor))pickup.position[1]=floor;
        else if(!floorless_allowed)return false;}
    pickup.yaw=authored_pose::MeshYaw(yaw,float(actor.rotation_units[1]));
    return true;
}
bool LoadOwnedBeans(const std::filesystem::path& root,const std::filesystem::path& map,
                    const hpvr_hp1_player_start_report& start,float yaw,
                    std::vector<GpuVertex>& vertices,std::vector<std::uint8_t>& pixels,
                    std::uint32_t& layers,std::vector<BeanDraw>& beans,
                    const std::vector<CollisionTriangle>* ground=nullptr){
    const auto census=wand::inspect_hp1_actor_visuals(map);
    const auto package=root/"System/HProps.u";
    const auto table=wand::inspect_hp1_package_link_table(package);
    if(census.status!=wand::Hp1ProfileStatus::ok||table.status!=wand::Hp1ProfileStatus::ok)return false;
    std::map<std::string,LoadedStaticMesh> meshes;
    auto pickup_actors=census.actors;
    struct RewardSource { std::int32_t actor; std::array<float,3> emission,landing; };
    std::map<std::int32_t,RewardSource> rewards;
    const auto map_name=AsciiFold(map.stem().string());
    const auto* reward_map=FindQuestMapByStem(map_name);
    const bool castle_rewards=reward_map&&HasCastleRewards(reward_map->id);
    const bool chest_slots=reward_map&&ChestInstanceSlotsReplaceDefaults(reward_map->id);
    std::int32_t random_container=0; // SetupRandomBeans may turn slot 0 into a frog
    if(map_name=="lev_tut1b"||castle_rewards)for(const auto& pot:census.actors){
        const auto cls=AsciiFold(pot.qualified_class_name);
        const bool cauldron=cls=="hprops.bronzecauldron";
        const bool chest=castle_rewards&&chest::IsChest(cls);
        if(!cauldron&&!chest&&!cls.starts_with("hprops.flipendovase"))continue;
        const auto def=std::ranges::find_if(table.exports,[&](const auto& e){
            return e.qualified_class_name=="Core.Class"&&!e.object_path.empty()&&AsciiFold(e.object_path.back())==cls.substr(7);});
        if(def==table.exports.end())return false;
        const auto defaults=wand::inspect_hp1_class_visual_defaults(package,def->reference);
        if(defaults.status!=wand::Hp1ProfileStatus::ok)return false;
        std::vector<wand::Hp1ClassDefaultProperty> properties;
        if(chest&&(cls=="hprops.ironchest"||cls=="hprops.woodchest"||cls=="hprops.goldchest")){
            const auto base=std::ranges::find_if(table.exports,[](const auto& e){
                return e.qualified_class_name=="Core.Class"&&!e.object_path.empty()&&AsciiFold(e.object_path.back())=="bronzechest";
            });
            if(base==table.exports.end())return false;
            const auto inherited=wand::inspect_hp1_class_visual_defaults(package,base->reference);
            if(inherited.status!=wand::Hp1ProfileStatus::ok)return false;
            properties=inherited.serialized_properties;
        }
        properties.insert(properties.end(),defaults.serialized_properties.begin(),defaults.serialized_properties.end());
        properties.insert(properties.end(),pot.serialized_properties.begin(),pot.serialized_properties.end());
        std::map<unsigned,std::string> colors;
        unsigned count=1;
        bool random_beans=false;
        for(const auto& p:properties){
            const auto key=AsciiFold(p.name);
            if((cauldron||chest)&&key=="inumberofbeans"&&p.value.size()==4){
                std::uint32_t n=0;std::memcpy(&n,p.value.data(),4);count=std::min(n,16U);
            }
            if(chest&&key=="brandombeans"&&p.boolean_value_serialized)random_beans=p.boolean_value;
            // bronzecauldron spells it bRandomBean and is True by class default; its SetupRandomBeans caps the count at 3.
            if(cauldron&&key=="brandombean"&&p.boolean_value_serialized)random_beans=p.boolean_value;
            // Retail Spawn(EjectedObjects[i]): an instance entry replaces the class-default
            // slot, so a ChocolateFrog or None override never leaks the inherited bean.
            if(chest_slots&&chest&&key=="ejectedobjects"){
                const auto slot=unsigned(std::max<std::int64_t>(0,p.array_index));colors.erase(slot);
                if(!p.object_path.empty()&&AsciiFold(p.object_path.back())=="chocolatefrog"){colors[slot]="harrypotter.chocolatefrog";continue;}
            }
            if((((cauldron||chest)&&key=="ejectedobjects")||(!cauldron&&!chest&&key=="transforminto"))&&!p.object_path.empty()){
                const auto name=AsciiFold(p.object_path.back());
                if(name.ends_with("bean")||(chest&&chest::RewardCardId("hprops."+name)))
                    colors[cauldron||chest?unsigned(std::max<std::int64_t>(0,p.array_index)):0]="hprops."+name;
            }
        }
        if(random_beans){
            if(count)random_container=pot.actor_reference;
            if(cauldron)count=std::min(count,3U);
            constexpr std::array<const char*,5> types{"hprops.bluejellybean","hprops.greenjellybean","hprops.spottedjellybean",
                "hprops.greenpurplecheckerbean","hprops.redblackstripebean"};
            std::uint32_t seed=static_cast<std::uint32_t>(pot.actor_reference);
            for(unsigned index=0;index<count;++index){seed=seed*1664525U+1013904223U;colors[index]=types[seed%types.size()];}
        }
        for(const auto& [index,color]:colors){
            if(index>=count)continue;
            auto actor=pot;actor.actor_reference=0x20000000+pot.actor_reference*16+static_cast<std::int32_t>(index);
            actor.qualified_class_name=color;actor.draw_scale=1;actor.hidden=false;actor.location_serialized=true;
            pickup_actors.push_back(actor);
            const float launch_yaw=authored_pose::HeadingYaw(yaw,float(pot.rotation_units[1]+(cauldron?5000:0)));
            auto emission=ActorLocalPosition(pot,start,yaw);
            const auto forward=RotateYaw({0,0,-1},launch_yaw);
            if(!cauldron&&!chest)emission=AddVector(emission,ScaleVector(forward,20*kMetersPerUnrealUnit));
            std::array<float,3> velocity=ScaleVector(forward,80*kMetersPerUnrealUnit);
            for(const auto& property:properties)if((cauldron||chest)&&unsigned(std::max<std::int64_t>(0,property.array_index))==index&&property.value.size()==12){
                const auto key=AsciiFold(property.name);
                if(key!="objectstartpoint"&&key!="objectstartvelocity")continue;
                std::array<float,3> value{};std::memcpy(value.data(),property.value.data(),12);
                const auto local=RotateYaw({value[1]*kMetersPerUnrealUnit,value[2]*kMetersPerUnrealUnit,-value[0]*kMetersPerUnrealUnit},
                    launch_yaw);
                if(key=="objectstartpoint")emission=AddVector(ActorLocalPosition(pot,start,yaw),local);
                else velocity=local;
            }
            if(color=="harrypotter.chocolatefrog")velocity=ScaleVector(velocity,2); // GenerateObject: frog Velocity = vel*2
            auto landing=AddVector(emission,ScaleVector(velocity,.7F));
            if(ground){float floor=0;if(FindPropGroundBelow(*ground,landing,&floor))landing[1]=floor+.18F;}
            rewards.emplace(actor.actor_reference,RewardSource{pot.actor_reference,emission,landing});
        }
    }
    if(castle_rewards)for(const auto& source:census.actors){
        if(AsciiFold(source.qualified_class_name)!="hpbase.spawnthingy")continue;
        std::string spawn_class;
        for(const auto& property:source.serialized_properties)
            if(AsciiFold(property.name)=="spawnclass"&&property.object_reference_serialized)
                for(const auto& part:property.object_path){if(!spawn_class.empty())spawn_class+='.';spawn_class+=part;}
        const auto name=AsciiFold(spawn_class);
        const bool frog=name=="harrypotter.chocolatefrog"; // Lev5_Final SpawnFrogs / SpawnDaFrogs
        if(!frog&&(!name.starts_with("hprops.")||(!name.ends_with("bean")&&!chest::RewardCardId(name))))continue;
        auto actor=source;
        actor.actor_reference=0x30000000+source.actor_reference;
        actor.qualified_class_name=spawn_class;actor.hidden=false;actor.draw_scale=1;
        pickup_actors.push_back(std::move(actor));
        const auto emission=ActorLocalPosition(source,start,yaw);
        const auto forward=RotateYaw({0,0,-1},authored_pose::HeadingYaw(yaw,float(source.rotation_units[1])));
        auto landing=AddVector(emission,ScaleVector(forward,frog?0.0F:.65F)); // only a JellyBean is thrown
        if(ground){float floor=0;if(FindPropGroundBelow(*ground,landing,&floor))landing[1]=floor+.18F;}
        rewards.emplace(0x30000000+source.actor_reference,RewardSource{source.actor_reference,emission,landing});
    }
    // A row that places no frog cooks one as the mesh of its random ones.
    const bool frog_model=random_container&&std::ranges::none_of(pickup_actors,[&](const auto& a){
        return castle_rewards&&!a.hidden&&AsciiFold(a.qualified_class_name)=="harrypotter.chocolatefrog";});
    if(frog_model){
        auto actor=*std::ranges::find(census.actors,random_container,&wand::Hp1ActorVisual::actor_reference);
        actor.actor_reference=random_frogs::kModel;actor.qualified_class_name="HarryPotter.ChocolateFrog";actor.hidden=false;actor.draw_scale=1;
        const auto at=ActorLocalPosition(actor,start,yaw);
        rewards.emplace(random_frogs::kModel,RewardSource{random_frogs::kModel,at,at});pickup_actors.push_back(std::move(actor));
    }
    for(const auto& actor:pickup_actors){
        const auto name=AsciiFold(actor.qualified_class_name);
        if(!name.starts_with("hprops.")||!name.ends_with("bean")||actor.hidden||!actor.location_serialized)continue;
        if(!meshes.contains(name)){
            const auto def=std::ranges::find_if(table.exports,[&](const auto& e){
                return e.qualified_class_name=="Core.Class"&&!e.object_path.empty()&&
                    AsciiFold(e.object_path.back())==name.substr(7);});
            if(def==table.exports.end())return false;
            const auto defaults=wand::inspect_hp1_class_visual_defaults(package,def->reference);
            LoadedStaticMesh mesh;
            if(defaults.status!=wand::Hp1ProfileStatus::ok||!LoadStaticMesh(package.string(),defaults.mesh_reference,layers,&mesh)||
                layers+mesh.report.texture_layer_count>kMaximumCombinedTextureLayers)return false;
            layers+=mesh.report.texture_layer_count;pixels.insert(pixels.end(),mesh.textures.begin(),mesh.textures.end());
            meshes.emplace(name,std::move(mesh));
        }
        const auto& mesh=meshes.at(name);
        BeanDraw bean{actor.actor_reference,static_cast<std::uint32_t>(vertices.size()),
            static_cast<std::uint32_t>(mesh.vertices.size()),ActorLocalPosition(actor,start,yaw)};
        for(const auto& v:mesh.vertices)vertices.push_back({
            {v.position_m[0]*actor.draw_scale,v.position_m[1]*actor.draw_scale,v.position_m[2]*actor.draw_scale},
            {v.texture_uv[0],v.texture_uv[1]},{0,0},mesh.layer_base+v.texture_layer,v.polygon_flags,0,0xc8c8c8U});
        if(const auto reward=rewards.find(actor.actor_reference);reward!=rewards.end()){
            bean.source_actor=reward->second.actor;bean.emission=reward->second.emission;bean.position=reward->second.landing;
        }
        beans.push_back(bean);
    }
    HPVR_LOGI("[hpvr.quest.beans] status=READY actors=%zu colors=%zu",beans.size(),meshes.size());
    // pickup_actors = the census plus chest-spawned rewards (chest ChocolateFrogs).
    for(const auto& actor:pickup_actors)if((map_name=="lev_tut1"&&(actor.actor_reference==1778||actor.actor_reference==1617))||
        ((castle_rewards||actor.actor_reference==random_frogs::kModel)&&AsciiFold(actor.qualified_class_name)=="harrypotter.chocolatefrog"&&!actor.hidden)){
        const bool frog=AsciiFold(actor.qualified_class_name)=="harrypotter.chocolatefrog";
        // Every frog is the same actor-local animation: one vertex range and one
        // set of texture layers serve them all (Lev2_HogFront has 11).
        if(const auto shared=std::ranges::find(beans,1U,&BeanDraw::kind);frog&&shared!=beans.end()){
            auto pickup=*shared;pickup.actor_reference=actor.actor_reference;pickup.position=pickup.emission={};pickup.source_actor=0;
            if(!PlaceChocolateFrog(pickup,actor,ActorLocalPosition(actor,start,yaw),yaw,ground,reward_map&&UsesGenericCast(reward_map->id)))return false;
            if(const auto reward=rewards.find(actor.actor_reference);reward!=rewards.end()){
                pickup.source_actor=reward->second.actor;pickup.emission=reward->second.emission;pickup.position=reward->second.landing;
                pickup.position[1]-=.18F;}
            beans.push_back(pickup);continue;
        }
        const auto pkg=root/(frog?"System/HarryPotter.u":"System/HProps.u");
        if(frog){
            LoadedCharacterMesh mesh;if(!LoadCharacterMesh(pkg.string(),1677,layers,&mesh))return false;
            const auto skin=wand::load_hp1_skeletal_skin(pkg,1677);
            const auto animation=wand::load_hp1_animation(pkg,skin.census.animation_reference);
            if(skin.status!=wand::Hp1ProfileStatus::ok||animation.status!=wand::Hp1ProfileStatus::ok)return false;
            const auto sequence=[&](std::string_view name){
                for(std::size_t i=0;i<animation.sequences.size();++i)if(AsciiFold(animation.sequences[i].name)==name)return i;
                return animation.sequences.size();
            };
            const auto croak=sequence("croak"),hop=sequence("hop"),breath=sequence("breath");
            if(std::max({croak,hop,breath})>=animation.sequences.size())return false;
            const auto rest=wand::sample_hp1_skeletal_animation(skin,animation,croak,0);
            if(rest.status!=wand::Hp1ProfileStatus::ok)return false;
            const float scale=kMetersPerUnrealUnit*.5F;
            float foot=std::numeric_limits<float>::infinity();
            for(const auto& v:mesh.vertices)foot=std::min(foot,rest.points.at(v.point_index).z*scale);
            BeanDraw pickup{actor.actor_reference,static_cast<std::uint32_t>(vertices.size()),
                static_cast<std::uint32_t>(mesh.vertices.size()),ActorLocalPosition(actor,start,yaw),1};
            if(!PlaceChocolateFrog(pickup,actor,pickup.position,yaw,ground,reward_map&&UsesGenericCast(reward_map->id)))return false;
            if(const auto reward=rewards.find(actor.actor_reference);reward!=rewards.end()){ // chest-ejected frog
                pickup.source_actor=reward->second.actor;pickup.emission=reward->second.emission;pickup.position=reward->second.landing;
                pickup.position[1]-=.18F;}
            const std::array<std::size_t,4> clips{croak,hop,breath,hop};
            const std::array<float,4> duration{animation.moves[croak].track_time,animation.moves[hop].track_time,1.67F,animation.moves[hop].track_time};
            pickup.duration=duration[0]+duration[1]+duration[2]+duration[3];
            pickup.frames=static_cast<unsigned>(std::ceil(pickup.duration*30));
            for(unsigned frame=0;frame<pickup.frames;++frame){
                float time=pickup.duration*frame/pickup.frames;unsigned part=0;
                while(part<3&&time>=duration[part])time-=duration[part++];
                const auto pose=wand::sample_hp1_skeletal_animation(skin,animation,clips[part],
                    std::fmod(time*(part==2?.6F:1.0F),animation.moves[clips[part]].track_time));
                if(pose.status!=wand::Hp1ProfileStatus::ok)return false;
                for(const auto& v:mesh.vertices){
                    const auto& p=pose.points.at(v.point_index);
                    vertices.push_back({{p.y*scale,p.z*scale-foot,p.x*scale},{v.texture_uv[0],v.texture_uv[1]},
                        {0,0},layers+v.texture_layer,v.polygon_flags,0,0xe8e8e8U});
                }
            }
            layers+=mesh.report.texture_layer_count;if(layers>kMaximumCombinedTextureLayers)return false;
            pixels.insert(pixels.end(),mesh.textures.begin(),mesh.textures.end());
            beans.push_back(pickup);continue;
        }
        LoadedStaticMesh mesh;if(!LoadStaticMesh(pkg.string(),frog?1677:1709,layers,&mesh))return false;
        if(layers+mesh.report.texture_layer_count>kMaximumCombinedTextureLayers)return false;
        if(!frog){
            const auto texture=wand::load_hp1_p8_texture(pkg,1766);
            if(texture.status!=wand::Hp1ProfileStatus::ok||texture.mips.empty())return false;
            for(unsigned y=0;y<256;++y)for(unsigned x=0;x<256;++x){
                const auto src=(std::size_t(y*texture.mips[0].height/256)*texture.mips[0].width+x*texture.mips[0].width/256)*4;
                std::copy_n(texture.rgba8.begin()+src,4,mesh.textures.begin()+(y*256+x)*4);
            }
        }
        layers+=mesh.report.texture_layer_count;pixels.insert(pixels.end(),mesh.textures.begin(),mesh.textures.end());
        BeanDraw pickup{actor.actor_reference,static_cast<std::uint32_t>(vertices.size()),static_cast<std::uint32_t>(mesh.vertices.size()),
            ActorLocalPosition(actor,start,yaw),frog?1U:2U};
        for(const auto& v:mesh.vertices)vertices.push_back({
            {v.position_m[0]*.5F,v.position_m[1]*.5F,v.position_m[2]*.5F},
            {v.texture_uv[0],v.texture_uv[1]},{0,0},mesh.layer_base+v.texture_layer,v.polygon_flags,0,0xe8e8e8U});
        beans.push_back(pickup);
    }
    if(map_name=="lev_tut2"||castle_rewards){
        const auto manifest=wand::build_hp1_character_manifest(root,map,0,{},true);
        if(manifest.status!=wand::Hp1ProfileStatus::ok){
            HPVR_LOGE("[hpvr.quest.cards] status=MANIFEST_FAILED error=%s",manifest.error.c_str());return false;
        }
        auto cards=manifest.actors;
        const auto icon_class=std::ranges::find_if(table.exports,[](const auto& e){return e.qualified_class_name=="Core.Class"&&
            !e.object_path.empty()&&AsciiFold(e.object_path.back())=="wizzardcardicon";});
        if(icon_class==table.exports.end())return false;
        const auto icon=wand::inspect_hp1_class_visual_defaults(package,icon_class->reference);
        if(icon.status!=wand::Hp1ProfileStatus::ok||icon.mesh_reference<=0){
            HPVR_LOGE("[hpvr.quest.cards] status=ICON_FAILED error=%s",icon.error.c_str());return false;
        }
        if(castle_rewards)for(const auto& reward:pickup_actors)if(rewards.contains(reward.actor_reference)&&chest::RewardCardId(AsciiFold(reward.qualified_class_name))){
            const auto def=std::ranges::find_if(table.exports,[&](const auto& e){return e.qualified_class_name=="Core.Class"&&
                !e.object_path.empty()&&AsciiFold(e.object_path.back())==AsciiFold(reward.qualified_class_name).substr(7);});
            if(def==table.exports.end())return false;
            const auto defaults=wand::inspect_hp1_class_visual_defaults(package,def->reference);
            if(defaults.status!=wand::Hp1ProfileStatus::ok)return false;
            wand::Hp1CharacterActor card;card.mesh_package=package;card.mesh_reference=icon.mesh_reference;card.draw_scale=icon.draw_scale;
            card.actor_reference=reward.actor_reference;card.qualified_class_name=reward.qualified_class_name;
            card.location_unreal=reward.location_unreal;card.skins.clear();
            for(const auto& property:defaults.serialized_properties)if(AsciiFold(property.name)=="skin"&&property.object_reference>0)
                card.skins.push_back({0,package,property.object_reference});
            if(card.skins.empty()){
                HPVR_LOGE("[hpvr.quest.cards] status=SKIN_MISSING class=%s",reward.qualified_class_name.c_str());return false;
            }
            cards.push_back(std::move(card));
        }
        for(auto actor:cards){
            const auto cls=AsciiFold(actor.qualified_class_name);
            if(!cards::CardIdForClass(cls))continue; // placed cards from the card database.
            const auto def=std::ranges::find_if(table.exports,[&](const auto& e){return e.qualified_class_name=="Core.Class"&&
                !e.object_path.empty()&&AsciiFold(e.object_path.back())==cls.substr(7);});
            if(def==table.exports.end())return false;
            const auto defaults=wand::inspect_hp1_class_visual_defaults(package,def->reference);
            if(defaults.status!=wand::Hp1ProfileStatus::ok)return false;
            for(const auto& property:defaults.serialized_properties)if(AsciiFold(property.name)=="skin"&&property.object_reference>0){
                std::erase_if(actor.skins,[](const auto& skin){return skin.material_slot==0;});
                actor.skins.push_back({0,package,property.object_reference});
            }
            LoadedStaticMesh mesh;
            if(!LoadStaticMesh(actor.mesh_package.string(),actor.mesh_reference,layers,&mesh)||
               layers+mesh.report.texture_layer_count>kMaximumCombinedTextureLayers){
                HPVR_LOGE("[hpvr.quest.cards] status=MESH_FAILED class=%s",actor.qualified_class_name.c_str());return false;
            }
            for(const auto& skin:actor.skins){
                if(skin.material_slot>=mesh.report.texture_layer_count)return false;
                const bool masked=std::ranges::any_of(mesh.vertices,[&](const auto& v){
                    return v.texture_layer==skin.material_slot&&(v.polygon_flags&2U)!=0;
                });
                const auto texture=wand::load_hp1_p8_texture(skin.package,skin.reference,masked);
                if(texture.status!=wand::Hp1ProfileStatus::ok||texture.mips.empty()){
                    HPVR_LOGE("[hpvr.quest.cards] status=TEXTURE_FAILED ref=%d error=%s",skin.reference,texture.error.c_str());return false;
                }
                const auto& mip=texture.mips.front();
                constexpr std::size_t size=HPVR_HP1_SKELETAL_TEXTURE_SIZE;
                for(std::size_t y=0;y<size;++y)for(std::size_t x=0;x<size;++x){
                    const auto source=((y*mip.height/size)*mip.width+x*mip.width/size)*4;
                    const auto target=(skin.material_slot*size*size+y*size+x)*4;
                    std::copy_n(texture.rgba8.begin()+source,4,mesh.textures.begin()+target);
                }
            }
            const auto position=RotateYaw({actor.location_unreal.y*kMetersPerUnrealUnit-start.position_m[0],
                actor.location_unreal.z*kMetersPerUnrealUnit-start.position_m[1],
                -actor.location_unreal.x*kMetersPerUnrealUnit-start.position_m[2]},yaw);
            BeanDraw pickup{actor.actor_reference,static_cast<std::uint32_t>(vertices.size()),
                static_cast<std::uint32_t>(mesh.vertices.size()),position,4};
            if(const auto reward=rewards.find(actor.actor_reference);reward!=rewards.end()){
                pickup.source_actor=reward->second.actor;pickup.emission=reward->second.emission;pickup.position=reward->second.landing;
            }
            for(const auto& v:mesh.vertices)vertices.push_back({
                {v.position_m[0]*actor.draw_scale,v.position_m[1]*actor.draw_scale,v.position_m[2]*actor.draw_scale},
                {v.texture_uv[0],v.texture_uv[1]},{0,0},mesh.layer_base+v.texture_layer,v.polygon_flags,0,0xe8e8e8U});
            pixels.insert(pixels.end(),mesh.textures.begin(),mesh.textures.end());
            layers+=mesh.report.texture_layer_count;beans.push_back(pickup);
        }
    }
    return beans.size()<=1024;
}

bool AppendOwnedFireTexture(
    const std::filesystem::path& data_root,
    const std::uint32_t layer_width,
    const std::uint32_t layer_height,
    std::vector<std::uint8_t>* const texture_rgba8,
    std::uint32_t* const texture_layers,
    std::uint32_t* const fire_texture_layer) {
    if (layer_width == 0 || layer_height == 0 || texture_rgba8 == nullptr ||
        texture_layers == nullptr || fire_texture_layer == nullptr ||
        *texture_layers >= kMaximumCombinedTextureLayers) {
        return false;
    }
    const auto texture = wand::load_hp1_p8_texture(
        data_root / "System/HPParticle.u", kFireTextureReference);
    if (texture.status != wand::Hp1ProfileStatus::ok ||
        texture.object_name != "PotFire08" || texture.mips.empty() ||
        texture.mips.front().width != 64 ||
        texture.mips.front().height != 64 ||
        texture.rgba8.size() != 64U * 64U * 4U) {
        HPVR_LOGE("[hpvr.quest.fire.texture] status=REJECTED ref=%d "
                  "object=%s error=%s",
                  kFireTextureReference, texture.object_name.c_str(),
                  texture.error.c_str());
        return false;
    }
    *fire_texture_layer = *texture_layers;
    const std::size_t layer_bytes =
        static_cast<std::size_t>(layer_width) * layer_height * 4U;
    const std::size_t output_begin = texture_rgba8->size();
    texture_rgba8->resize(output_begin + layer_bytes);
    // Share the existing layer: fire in the upper-left quadrant, the original
    // 128px Flipendo particle in the upper-right. No extra texture-array layer.
    for (std::uint32_t y = 0; y < layer_height/2; ++y) {
        const std::uint32_t source_y = y * 64U / (layer_height/2);
        for (std::uint32_t x = 0; x < layer_width/2; ++x) {
            const std::uint32_t source_x = x * 64U / (layer_width/2);
            const std::size_t source =
                (static_cast<std::size_t>(source_y) * 64U + source_x) * 4U;
            const std::size_t destination = output_begin +
                (static_cast<std::size_t>(y) * layer_width + x) * 4U;
            std::copy_n(texture.rgba8.data() + source, 4,
                        texture_rgba8->begin() + destination);
        }
    }
    const auto flip=wand::load_hp1_p8_texture(data_root/"System/HPParticle.u",100);
    if(flip.status!=wand::Hp1ProfileStatus::ok||flip.object_name!="Particle_02"||flip.mips.empty())return false;
    const auto& mip=flip.mips.front();
    for(std::uint32_t y=0;y<layer_height/2;++y)for(std::uint32_t x=0;x<layer_width/2;++x){
        const auto source=((y*mip.height/(layer_height/2))*mip.width+x*mip.width/(layer_width/2))*4;
        const auto destination=output_begin+(std::size_t(y)*layer_width+x+layer_width/2)*4;
        std::copy_n(flip.rgba8.data()+source,4,texture_rgba8->begin()+destination);
    }
    // Original additive candle core and broad corona share the unused lower
    // half. They need no bloom pass or additional texture-array layer.
    for(unsigned quadrant=0;quadrant<2;++quadrant){
        const auto image=wand::load_hp1_p8_texture(data_root/"System/HPParticle.u",quadrant?20:640);
        if(image.status!=wand::Hp1ProfileStatus::ok||image.object_name!=(quadrant?"CandleF":"glow00")||image.mips.empty())return false;
        const auto& level=image.mips.front();
        for(std::uint32_t y=0;y<layer_height/2;++y)for(std::uint32_t x=0;x<layer_width/2;++x){
            const auto source=((y*level.height/(layer_height/2))*level.width+x*level.width/(layer_width/2))*4;
            const auto destination=output_begin+(std::size_t(y+layer_height/2)*layer_width+x+quadrant*layer_width/2)*4;
            std::copy_n(image.rgba8.data()+source,4,texture_rgba8->begin()+destination);
        }
    }
    ++*texture_layers;
    HPVR_LOGI("[hpvr.quest.fire.texture] status=READY "
              "source=HPParticle.PotFire08 ref=%d source_size=64x64 "
              "layer=%u layer_size=%ux%u runtime_owned_data=YES",
              kFireTextureReference, *fire_texture_layer,
              layer_width, layer_height);
    return true;
}

bool LoadOwnedSceneProps(
    const std::filesystem::path& data_root,
    const std::filesystem::path& map_package,
    const hpvr_hp1_player_start_report& player_start,
    const float player_start_yaw,
    const std::vector<SceneLight>& lights,
    const std::vector<CollisionTriangle>& collision_triangles,
    std::vector<GpuVertex>* const vertices,
    std::vector<std::uint8_t>* const texture_rgba8,
    std::uint32_t* const texture_layers,
    std::uint32_t* const fixture_vertex_count,
    std::size_t* const fixture_actor_count,
    std::vector<GlowEmitter>* const glows,
    std::vector<FlameEmitter>* const flames=nullptr,
    std::vector<KnightDraw>* const knights=nullptr) {
    if (vertices == nullptr || texture_rgba8 == nullptr ||
        texture_layers == nullptr || fixture_vertex_count == nullptr ||
        fixture_actor_count == nullptr || glows == nullptr) return false;
    struct Definition {
        std::string_view class_name;
        std::int32_t class_reference;
        std::int32_t mesh_reference;
    };
    constexpr std::array<Definition, 13> definitions{{
        {"hprops.lamppost", 415, 1292},
        {"hprops.singlecandlestick", 376, 1495},
        {"hprops.threearmfloorcandlestick", 400, 1556},
        {"hprops.knight", 114, 152},
        {"hprops.rectanglewoodtable",580,1471},
        {"hprops.gregorysmarmy",237,1145},
        {"hprops.transblackboard",404,1564},
        {"hprops.transtrestletable",418,1590},
        {"hprops.hogwartsurn",277,1275},
        {"hprops.hunchbackwitch",391,1283},  // four classes never cooked
        {"hprops.hogtrestlebench",273,1267},
        {"hprops.twotierchandalier",789,1663},
        {"hprops.transteacherschair",689,1586},
    }};
    const auto actors = wand::inspect_hp1_actor_visuals(map_package);
    if (actors.status != wand::Hp1ProfileStatus::ok) return false;
    const std::string props_package =
        (data_root / "System/HProps.u").string();
    std::map<std::string, LoadedStaticMesh> meshes;
    std::uint32_t next_layer = *texture_layers;
    for (const auto& definition : definitions) {
        const auto defaults = wand::inspect_hp1_class_visual_defaults(
            props_package, definition.class_reference);
        if (defaults.status != wand::Hp1ProfileStatus::ok ||
            defaults.mesh_reference != definition.mesh_reference) {
            HPVR_LOGE("[hpvr.quest.fixtures] status=DEFAULTS_REJECTED "
                      "class=%.*s mesh=%d error=%s",
                      static_cast<int>(definition.class_name.size()),
                      definition.class_name.data(), defaults.mesh_reference,
                      defaults.error.c_str());
            return false;
        }
        LoadedStaticMesh mesh;
        if (!LoadStaticMesh(props_package, definition.mesh_reference,
                            next_layer, &mesh) ||
            mesh.report.texture_layer_count >
                kMaximumCombinedTextureLayers - next_layer) return false;
        next_layer += mesh.report.texture_layer_count;
        texture_rgba8->insert(texture_rgba8->end(), mesh.textures.begin(),
                              mesh.textures.end());
        meshes.emplace(std::string(definition.class_name), std::move(mesh));
    }
    const std::size_t first_vertex = vertices->size();
    std::size_t actor_count = 0;
    std::size_t fixture_glow_count = 0;
    std::size_t knight_count = 0;
    (void)collision_triangles;  // no floor probe
    for (const auto& actor : actors.actors) {
        const auto actor_class = AsciiFold(actor.qualified_class_name);
        const auto found = meshes.find(actor_class);
        if (found == meshes.end() || !actor.location_serialized ||
            actor.hidden || actor.rotation_units[0] != 0 ||
            actor.rotation_units[2] != 0 || !std::isfinite(actor.draw_scale) ||
            actor.draw_scale <= 0.0F) continue;
        auto actor_position =
            ActorLocalPosition(actor, player_start, player_start_yaw);
        // One authored rule for every class (quest_authored_pose.h): the
        // facing yaw and the mesh Origin on Location. The books, lamps and tables
        // stand on their floors by themselves; no floor probe and no per-class turn.
        // chandeliers, benches, witch and chair follow the same rule.
        const float actor_yaw = authored_pose::MeshYaw(player_start_yaw, static_cast<float>(actor.rotation_units[1]));
        actor_position = SubtractVector(actor_position, RotateYaw(ScaleVector(found->second.frame.pivot, actor.draw_scale), actor_yaw));
        if (actor_class == "hprops.knight") ++knight_count;
        if(knights&&actor_class=="hprops.knight")
            {knights->push_back({actor_position,actor_yaw,actor.draw_scale,float(actor.actor_reference%17)*.7F,found->second.layer_base});
             knights->back().actor=actor.actor_reference;}
        for (const auto& source : found->second.vertices) {
            const auto oriented = RotateYaw(
                {source.position_m[0] * actor.draw_scale,
                 source.position_m[1] * actor.draw_scale,
                 source.position_m[2] * actor.draw_scale}, actor_yaw);
            const std::array<float, 3> local{
                actor_position[0] + oriented[0],
                actor_position[1] + oriented[1],
                actor_position[2] + oriented[2]};
            vertices->push_back({
                {local[0], local[1], local[2]},
                {source.texture_uv[0], source.texture_uv[1]},
                {0.0F, 0.0F},
                found->second.layer_base + source.texture_layer,
                source.polygon_flags|((knights&&actor_class=="hprops.knight")?1U:0U),
                0U,
                PackAuthoredLighting(local, lights)});
        }
        const auto transform_anchor = [&](const std::array<float, 3>& anchor) {
            const auto oriented = RotateYaw(
                {anchor[0] * actor.draw_scale,
                 anchor[1] * actor.draw_scale,
                 anchor[2] * actor.draw_scale}, actor_yaw);
            return std::array<float, 3>{
                actor_position[0] + oriented[0],
                actor_position[1] + oriented[1],
                actor_position[2] + oriented[2]};
        };
        const float phase =
            static_cast<float>(actor.actor_reference & 255) * 0.071F;
        if(flames&&(actor_class=="hprops.singlecandlestick"||actor_class=="hprops.threearmfloorcandlestick")){
            const bool three=actor_class=="hprops.threearmfloorcandlestick";
            for(unsigned wick=0;wick<(three?3U:1U);++wick){
                float high=-1000,min_x=1000,max_x=-1000,min_z=1000,max_z=-1000;
                for(const auto& v:found->second.vertices){
                    const float x=v.position_m[0];
                    const unsigned group=x<-.12F?0U:x>.12F?2U:1U;
                    if(three&&group!=wick)continue;
                    high=std::max(high,v.position_m[1]);
                }
                for(const auto& v:found->second.vertices){
                    const unsigned group=v.position_m[0]<-.12F?0U:v.position_m[0]>.12F?2U:1U;
                    // The wax top is not horizontal: the highest vertex alone
                    // is a corner, not the wick. Center the upper wax shaft.
                    const float band=(found->second.report.bounds_max_m[1]-found->second.report.bounds_min_m[1])*.12F;
                    if((three&&group!=wick)||v.position_m[1]<high-band)continue;
                    min_x=std::min(min_x,v.position_m[0]);max_x=std::max(max_x,v.position_m[0]);
                    min_z=std::min(min_z,v.position_m[2]);max_z=std::max(max_z,v.position_m[2]);
                }
                if(high<-100)return false;
                flames->push_back({transform_anchor({(min_x+max_x)*.5F,high,(min_z+max_z)*.5F}),phase+wick,.32F});
            }
        }
        if(flames&&actor_class=="hprops.twotierchandalier"){ // as LoadChallengeProps lights them
            const auto wicks=fixtures::ChandelierWickPositions(found->second.vertices);
            for(std::size_t wick=0;wick<wicks.size();++wick)flames->push_back({transform_anchor(wicks[wick]),phase+float(wick),.32F});
            glows->push_back({ActorLocalPosition(actor,player_start,player_start_yaw),.45F*actor.draw_scale,.35F,phase});
            ++fixture_glow_count;
        }
        if (actor_class == "hprops.lamppost") {
            const float minimum_y = found->second.report.bounds_min_m[1];
            const float maximum_y = found->second.report.bounds_max_m[1];
            const auto position = transform_anchor(
                {0.0F, maximum_y - (maximum_y - minimum_y) * 0.22F, 0.0F});
            glows->push_back({position, 0.36F * actor.draw_scale,
                              0.62F, phase});
            ++fixture_glow_count;
        }
        ++actor_count;
    }
    if(knights){
        const auto skin=wand::load_hp1_skeletal_skin(props_package,152);
        const auto anim=wand::load_hp1_animation(props_package,1511);
        const auto mesh=wand::build_hp1_skeletal_triangle_mesh(props_package,152,kMetersPerUnrealUnit);
        if(skin.status!=wand::Hp1ProfileStatus::ok||anim.status!=wand::Hp1ProfileStatus::ok||mesh.status!=wand::Hp1ProfileStatus::ok)return false;
        const std::array<std::pair<std::string_view,float>,8> phases{{{"idle2lookright",.666667F},{"lookright",2.0F},
            {"lookright2idle",.666667F},{"idle",3.0F},{"idle2lookleft",.666667F},{"lookleft",2.0F},
            {"lookleft2idle",.666667F},{"idle",3.0F}}};
        for(auto& draw:*knights){
            draw.first=static_cast<std::uint32_t>(vertices->size());draw.count=static_cast<std::uint32_t>(mesh.vertices.size());draw.frames=380;
            for(unsigned frame=0;frame<draw.frames;++frame){
                float t=float(frame)/30;auto phase=phases.begin();
                while(phase+1!=phases.end()&&t>=phase->second){t-=phase->second;++phase;}
                const auto seq=std::ranges::find_if(anim.sequences,[&](const auto& s){return AsciiFold(s.name)==phase->first;});
                if(seq==anim.sequences.end())return false;
                const auto index=static_cast<std::size_t>(seq-anim.sequences.begin());
                const bool transition=phase->first.find('2')!=std::string_view::npos;
                const auto pose=wand::sample_hp1_skeletal_animation(skin,anim,index,t,!transition);
                if(pose.status!=wand::Hp1ProfileStatus::ok)return false;
                float floor=1000;
                for(const auto& v:mesh.vertices)floor=std::min(floor,pose.points[v.point_index].z*kMetersPerUnrealUnit*draw.scale);
                for(const auto& v:mesh.vertices){
                    const auto& p=pose.points[v.point_index];const float scale=kMetersPerUnrealUnit*draw.scale;
                    auto local=RotateYaw({p.y*scale,p.z*scale-floor,p.x*scale},draw.yaw);
                    // Origin was positioned for the centered static mesh; animated feet use the same pedestal.
                    local=AddVector(local,AddVector(draw.origin,{0,meshes.at("hprops.knight").report.bounds_min_m[1]*draw.scale,0}));
                    vertices->push_back({{local[0],local[1],local[2]},{v.texture_uv[0],v.texture_uv[1]},{0,0},
                        draw.layer+v.material_index,v.polygon_flags,0,PackAuthoredLighting(local,lights)});
                }
            }
        }
    }
    const std::size_t added = vertices->size() - first_vertex;
    if (actor_count != 78 /*60 + 18*/ || knight_count != 6 || added == 0 ||
        added > std::numeric_limits<std::uint32_t>::max()) {
        HPVR_LOGE("[hpvr.quest.fixtures] status=COUNT_REJECTED actors=%zu "
                  "vertices=%zu", actor_count, added);
        return false;
    }
    *fixture_vertex_count = static_cast<std::uint32_t>(added);
    *fixture_actor_count = actor_count;
    *texture_layers = next_layer;
    HPVR_LOGI("[hpvr.quest.props] status=READY actors=%zu vertices=%u "
              "meshes=%zu layers=%u knight_actors=%zu fixture_glows=%zu",
              actor_count, *fixture_vertex_count, meshes.size(), next_layer,
              knight_count, fixture_glow_count);
    return true;
}

bool LoadIntroDoors(
    const std::filesystem::path& data_root,
    const std::filesystem::path& map_package,
    const hpvr_hp1_player_start_report& player_start, float player_yaw,
    const std::vector<SceneLight>& lights, std::uint32_t width, std::uint32_t height,
    std::vector<GpuVertex>* vertices, std::vector<std::uint8_t>* pixels,
    std::uint32_t* layers, std::vector<DoorDraw>* doors) {
    const auto first_mover_vertex=vertices->size();
    std::map<std::string,std::set<std::uint32_t>> shared_materials;
    const auto bsp_context=wand::prepare_hp1_bsp_build_context(data_root,map_package);
    if(bsp_context.status()!=wand::Hp1ProfileStatus::ok){
        HPVR_LOGE("[hpvr.quest.doors] status=CONTEXT_REJECTED error=%s",std::string(bsp_context.error()).c_str());
        return false;
    }
    const auto actors = wand::inspect_hp1_actor_visuals(map_package);
    if (actors.status != wand::Hp1ProfileStatus::ok) return false;
    auto ordered=actors.actors;
    std::stable_sort(ordered.begin(),ordered.end(),[](const auto& a,const auto& b){
        return (AsciiFold(a.tag)=="grandhalldoors")>(AsciiFold(b.tag)=="grandhalldoors");});
    for (const auto& actor : ordered) {
        const bool tutorial=AsciiFold(map_package.stem().string())=="lev_tut1";
        const auto cls=AsciiFold(actor.qualified_class_name);
        const bool grid_mover=cls=="engine.gridmover"||cls=="engine.gridmover2";  // Lev3_Dungeon GridMover14
        // Hub5.Mirror extends Mover: the Mirror of Erised brush (its yaw follows the finale runtime).
        const auto* mirror_row=cls=="hub5.mirror"?FindQuestMapByStem(map_package.filename().string()):nullptr;
        const bool finale_mirror=mirror_row&&HasFinaleRuntime(mirror_row->id);
        if ((!cls.starts_with("engine.")&&!finale_mirror)||(!cls.ends_with("mover")&&!grid_mover&&!finale_mirror) ||
            (tutorial&&AsciiFold(actor.tag) != "grandhalldoors"&&AsciiFold(actor.tag)!="fgsec1"&&AsciiFold(actor.tag)!="fgsec2"&&
             AsciiFold(actor.tag)!="mover"&&!tutorial_doors::DoorForTag(AsciiFold(actor.tag)))) continue;  // all 15
        std::int32_t brush = 0;
        std::array<float, 3> pre{};
        DoorDraw door;
        door.challenge=!tutorial;
        door.actor_reference=actor.actor_reference;door.initial_state=AsciiFold(actor.initial_state);
        door.looping=cls=="engine.loopmover";door.grid=grid_mover;
        door.opening=false;
        door.stay_open=std::max(0.0F,SerializedFloat(actor,"stayopentime",0,4));
        door.grid_increment=SerializedFloat(actor,"moveincrement",0,64)*kMetersPerUnrealUnit;
        door.tag = AsciiFold(actor.tag);
        door.pivot = ActorLocalPosition(actor, player_start, player_yaw);
        door.placement.pivot_scene=door.pivot;door.placement.player_yaw=player_yaw;
        door.placement.meters_per_unit=kMetersPerUnrealUnit;
        for(unsigned i=0;i<3;++i)door.placement.base_rotation_units[i]=static_cast<float>(actor.rotation_units[i]);
        door.motion.count=2;
        for (const auto& prop : actor.serialized_properties) {
            const auto name = AsciiFold(prop.name);
            if(name=="numkeys"&&prop.value.size()==1)door.motion.count=std::clamp(unsigned(prop.value[0]),1U,16U);
            const auto key_index=static_cast<std::uint64_t>(std::max<std::int64_t>(0,prop.array_index));
            if(name=="keypos"&&key_index<16&&prop.value.size()==12)
                std::memcpy(door.motion.keys[key_index].offset_unreal.data(),prop.value.data(),12);
            if(name=="keyrot"&&key_index<16&&prop.value.size()==12){
                std::array<std::int32_t,3> units{};std::memcpy(units.data(),prop.value.data(),12);
                for(unsigned i=0;i<3;++i)door.motion.keys[key_index].rotation_units[i]=static_cast<float>(units[i]);
            }
            if (name == "brush" && prop.object_reference_serialized) brush = prop.object_reference;
            if (name == "prepivot" && prop.value.size() == 12)
                std::memcpy(pre.data(), prop.value.data(), 12);
            if (name == "keyrot" && prop.array_index == 1 && prop.value.size() == 12) {
                std::int32_t yaw = 0;
                std::memcpy(&yaw, prop.value.data() + 4, 4);
                door.open_yaw = -static_cast<float>(yaw) * kTau / 65536.0F;
            }
            if (name == "movetime" && prop.value.size() == 4)
                std::memcpy(&door.duration, prop.value.data(), 4);
            if(name=="keypos"&&prop.array_index==1&&prop.value.size()==12){
                std::array<float,3> p;std::memcpy(p.data(),prop.value.data(),12);
                door.open_offset=RotateYaw({p[1]*kMetersPerUnrealUnit,p[2]*kMetersPerUnrealUnit,-p[0]*kMetersPerUnrealUnit},player_yaw);
            }
        }
        if (brush <= 0 || !std::isfinite(door.duration) || door.duration < 0.0F) {  // log the reject
            HPVR_LOGE("[hpvr.quest.doors] status=REJECTED actor=%d brush=%d duration=%f",actor.actor_reference,brush,door.duration);return false;}
        // Zero-time decorative movers still contribute visible, solid geometry.
        door.duration=std::max(.01F,door.duration);
        door.open_seconds=cls=="engine.gradualmover"?SerializedFloat(actor,"opentimes",0,1):door.duration;
        door.close_seconds=cls=="engine.gradualmover"?SerializedFloat(actor,"closetimes",0,.2F):door.duration;
        door.motion.seconds=door.open_seconds;
        if(door.grid){door.motion.count=1;door.motion.keys={};}
        if(!movers::Settle(door.motion,0)){HPVR_LOGE("[hpvr.quest.doors] status=SETTLE_REJECTED actor=%d",actor.actor_reference);return false;}
        const auto model = wand::build_hp1_textured_bsp_scene(
            data_root, map_package, kMetersPerUnrealUnit, 4096, brush, &bsp_context, door.grid);
        const bool camera_helper=AsciiFold(map_package.stem().string())=="lev_tut2"&&
            door.tag=="cammover"&&SerializedName(actor,"attachtag")=="rotateit"&&
            std::ranges::any_of(actors.actors,[](const auto& a){
                return AsciiFold(a.tag)=="rotateit"&&AsciiFold(a.qualified_class_name).find("cutcamerapos")!=std::string::npos;});
        door.collision_only=!tutorial&&model.decoded_texture_count==0&&
            (door.initial_state=="none"||camera_helper);
        if(!tutorial&&model.decoded_texture_count==0&&!door.collision_only){
            const auto authored=wand::load_hp1_brush_topology(map_package,brush);
            door.collision_only=authored.status==wand::Hp1ProfileStatus::ok&&!authored.surfaces.empty()&&
                std::ranges::all_of(authored.surfaces,[](const auto& surface){return surface.texture_reference==0;});
        }
        // Unshipped late maps: an untextured (PF_Invisible) mover
        // brush such as a Lev3_DungeonB Lumos platform stays solid but is not drawn.
        if(const auto* row=FindQuestMapByStem(map_package.filename().string());
           !tutorial&&row&&!UsesChapterOneRules(row->id)&&model.decoded_texture_count==0&&model.status==wand::Hp1ProfileStatus::ok)door.collision_only=true;
        if(cls=="engine.attachmover"&&model.decoded_texture_count==0){
            const auto tag=SerializedName(actor,"attachtag");
            door.collision_only=!tag.empty()&&std::ranges::any_of(actors.actors,[&](const auto& target){return AsciiFold(target.tag)==tag;});
        }
        // developer-preview rows accept a textured mover with a few fallback
        // (untextured) faces: Lev2_Fire2 Mover7, the DoxF drop, has 4 of 32 triangles. Shipped maps are unchanged.
        const auto* door_map=FindQuestMapByStem(map_package.filename().string());
        const bool preview_fallback=door_map&&HasDeveloperPreviewRules(door_map->id)/*kept when the row ships*/&&model.decoded_texture_count>0&&
            model.fallback_triangle_count*8<=model.vertices.size()/3;
        // Unshipped previews keep a mover with a few undecodable
        // surfaces (Lev3_Lumos Mover32: 2 fallback triangles); shipped maps stay strict.
        const bool fallback_allowed=door_map&&!UsesChapterOneRules(door_map->id)&&model.fallback_triangle_count*4<=model.vertices.size()/3;
        // Lev4_Sneak Mover9 has 2 triangles whose material does not decode;
        // the sneak previews keep them with the fallback texture instead of failing the map.
        const bool fallback_ok=door_map&&IsSneakQuestMap(door_map->id);
        // Lev5_Final movers whose textures live in another package keep the fallback material.
        const bool finale_fallback=door_map&&HasFinaleRuntime(door_map->id);
        if(finale_fallback&&model.fallback_triangle_count!=0)HPVR_LOGI("[hpvr.quest.doors] status=FALLBACK_MATERIAL actor=%s brush=%d triangles=%zu",
            actor.object_name.c_str(),brush,static_cast<std::size_t>(model.fallback_triangle_count));
        if (model.status != wand::Hp1ProfileStatus::ok || model.vertices.empty() ||
            (!door.collision_only&&model.fallback_triangle_count != 0&&!preview_fallback&&!fallback_allowed&&!fallback_ok&&!finale_fallback) || model.omitted_triangle_count != 0) {
            HPVR_LOGE("[hpvr.quest.doors] status=REJECTED actor=%s brush=%d error=%s vertices=%zu fallback=%u omitted=%u textures=%u collision_only=%d state=%s",  // diagnosis
                actor.object_name.c_str(), brush, model.error.c_str(), model.vertices.size(), unsigned(model.fallback_triangle_count),
                unsigned(model.omitted_triangle_count), unsigned(model.decoded_texture_count), int(door.collision_only), door.initial_state.c_str());
            return false;
        }
        if(model.restored_surface_count||(!door.collision_only&&model.fallback_triangle_count))  // never silent
            HPVR_LOGI("[hpvr.quest.doors] status=SURFACE_MATERIALS actor=%s brush=%d restored=%zu fallback_triangles=%zu",
                actor.object_name.c_str(),brush,model.restored_surface_count,model.fallback_triangle_count);
        std::vector<std::uint32_t> material_layers;
        for (std::uint32_t layer = 0; layer < model.texture_layer_count; ++layer) {
            std::vector<std::uint8_t> resized;resized.reserve(std::size_t(width)*height*4);
            for (std::uint32_t y = 0; y < height; ++y) {
                for (std::uint32_t x = 0; x < width; ++x) {
                    const auto sx = static_cast<std::uint64_t>(x) * model.texture_layer_width / width;
                    const auto sy = static_cast<std::uint64_t>(y) * model.texture_layer_height / height;
                    const auto offset = ((layer * model.texture_layer_height + sy) * model.texture_layer_width + sx) * 4U;
                    resized.insert(resized.end(), model.texture_rgba8.begin() + offset,
                                   model.texture_rgba8.begin() + offset + 4U);
                }
            }
            std::uint32_t shared=0;
            for(;shared<*layers;++shared)
                if(std::equal(resized.begin(),resized.end(),pixels->begin()+std::size_t(shared)*resized.size()))break;
            if(shared==*layers){
                if(*layers>=kMaximumCombinedTextureLayers)return false;
                pixels->insert(pixels->end(),resized.begin(),resized.end());++*layers;
            }
            material_layers.push_back(shared);
            if(layer>0&&layer<model.texture_layer_names.size())
                shared_materials[model.texture_layer_names[layer]].insert(shared);
        }
        door.first_vertex = static_cast<std::uint32_t>(vertices->size());
        const std::array<float, 3> prepivot{
            pre[1] * kMetersPerUnrealUnit, pre[2] * kMetersPerUnrealUnit,
            -pre[0] * kMetersPerUnrealUnit};
        const float yaw = player_yaw - static_cast<float>(actor.rotation_units[1]) * kTau / 65536.0F;
        // MainScale / PostScale of the brush actor (Mover40 PostScale 0.8,0.8,1).
        const auto brush_scale=AuthoredMoverScale(actor);
        const auto scaled=[&](const std::array<float,3>& scene,const std::array<float,3>& units){
            return movers::FromUnreal({movers::ToUnreal(scene)[0]*units[0],movers::ToUnreal(scene)[1]*units[1],movers::ToUnreal(scene)[2]*units[2]});};
        const bool yaw_only=tutorial&&actor.rotation_units[0]==0&&actor.rotation_units[2]==0;
        const auto style=[&](std::uint32_t flags,std::uint32_t layer){  // retail high bits; fire frames need consecutive layers
            flags=surface_pass::StripRetailHighBits(flags,false);
            for(unsigned k=1;(flags&surface_pass::kFlipbook)&&k<surface_pass::kFlipbookFrames;++k)
                if(layer+k>=material_layers.size()||material_layers[layer+k]!=material_layers[layer]+k)flags&=~surface_pass::kFlipbook;
            return flags;};
        for (const auto& v : model.vertices) {
            auto local=SubtractVector({v.position_m.x,v.position_m.y,v.position_m.z},prepivot);
            if(!brush_scale.identity())local=scaled(local,brush_scale.main);
            auto turned=yaw_only?RotateYaw(local,yaw):
                movers::RotateBrushLocal(local,door.placement.base_rotation_units,player_yaw);
            if(!brush_scale.identity())turned=movers::Yaw(scaled(movers::Yaw(turned,-player_yaw),brush_scale.post),player_yaw);
            const auto p=AddVector(door.pivot,turned);
            vertices->push_back({{p[0], p[1], p[2]}, {v.texture_uv[0], v.texture_uv[1]},
                {0.0F, 0.0F}, material_layers.at(v.texture_layer), style(v.polygon_flags,v.texture_layer),
                0U, PackAuthoredLighting(p, lights)});
        }
        door.vertex_count = static_cast<std::uint32_t>(vertices->size()) - door.first_vertex;
        if(brush_scale.mirrored())for(std::size_t i=door.first_vertex;i+2<vertices->size();i+=3)std::swap((*vertices)[i+1],(*vertices)[i+2]); // keep the winding
        HPVR_LOGI("[hpvr.quest.doors] status=READY actor=%s brush=%d vertices=%u key_yaw=%.3f",
                  actor.object_name.c_str(), brush, door.vertex_count, door.open_yaw);
        doors->push_back(std::move(door));
    }
    // Some brushes omit PF_Masked even though another brush uses the very
    // same gate texture with holes. Share only its authored alpha, and only
    // when every RGB texel matches; never infer transparency from black.
    const auto texels=std::size_t(width)*height,bytes=texels*4;
    std::set<std::uint32_t> masked_layers;
    for(const auto& [name,candidates]:shared_materials){
        (void)name;
        for(const auto source:candidates){
            const auto source_offset=std::size_t(source)*bytes;
            bool masked=false;
            for(std::size_t i=0;i<texels;++i)if((*pixels)[source_offset+i*4+3]==0){masked=true;break;}
            if(!masked)continue;
            for(const auto target:candidates){
                const auto target_offset=std::size_t(target)*bytes;
                bool same=true;
                for(std::size_t i=0;i<texels&&same;++i)for(unsigned c=0;c<3;++c)
                    if((*pixels)[source_offset+i*4+c]!=(*pixels)[target_offset+i*4+c]){same=false;break;}
                if(!same)continue;
                for(std::size_t i=0;i<texels;++i)(*pixels)[target_offset+i*4+3]=(*pixels)[source_offset+i*4+3];
                masked_layers.insert(target);
            }
        }
    }
    for(std::size_t i=first_mover_vertex;i<vertices->size();++i)
        if(masked_layers.contains((*vertices)[i].texture_layer))(*vertices)[i].polygon_flags|=2U;
    // Lev2_RemChase places no Mover at all.
    if(const auto* row=FindQuestMapByStem(map_package.filename().string());row&&IsRemembrallChase(row->id))return true;
    // Lev5_Chess places no Mover at all.
    const auto* mover_map=FindQuestMapByStem(map_package.filename().string());
    if(mover_map&&HasChessBoard(mover_map->id))return true;
    return AsciiFold(map_package.stem().string())=="lev_tut1"?doors->size()==15:!doors->empty();
}

// QuidGoal hoops: HPModels.QuidGoal is an Engine.Actor
// subclass, so the character manifest (HPBase baseChar/baseProps only) never
// admits it. Resolve its class-default skeletal mesh (QuidGoalMesh) directly.
bool AppendQuidGoalActors(const std::filesystem::path& data_root,const wand::Hp1ActorVisualCensus& census,
    std::vector<wand::Hp1CharacterActor>* actors){
    const auto package=data_root/"system/HPModels.u";
    const auto table=wand::inspect_hp1_package_link_table(package);
    if(table.status!=wand::Hp1ProfileStatus::ok)return false;
    const auto def=std::ranges::find_if(table.exports,[](const auto& e){
        return e.qualified_class_name=="Core.Class"&&!e.object_path.empty()&&AsciiFold(e.object_path.back())=="quidgoal";});
    if(def==table.exports.end())return false;
    const auto defaults=wand::inspect_hp1_class_visual_defaults(package,def->reference);
    if(defaults.status!=wand::Hp1ProfileStatus::ok||!defaults.mesh_serialized||defaults.mesh_reference<=0)return false;
    const auto mesh=std::ranges::find_if(table.exports,[&](const auto& e){return e.reference==defaults.mesh_reference;});
    if(mesh==table.exports.end()||mesh->qualified_class_name!="Engine.SkeletalMesh"||mesh->object_path.empty())return false;
    for(const auto& a:census.actors){
        if(AsciiFold(a.qualified_class_name)!="hpmodels.quidgoal"||!a.location_serialized)continue;
        if(std::ranges::any_of(*actors,[&](const auto& c){return c.actor_reference==a.actor_reference;}))continue;
        wand::Hp1CharacterActor goal;
        goal.actor_reference=a.actor_reference;goal.class_reference=a.class_reference;goal.actor_slot_index=a.actor_slot_index;
        goal.object_name=a.object_name;goal.qualified_class_name=a.qualified_class_name;
        goal.location_unreal=a.location_unreal;goal.rotation_units=a.rotation_units;
        goal.draw_scale=a.draw_scale_serialized?a.draw_scale:defaults.draw_scale_serialized?defaults.draw_scale:1.0F;
        goal.mesh_package=package;goal.mesh_package_name="HPModels";
        goal.mesh_reference=defaults.mesh_reference;goal.mesh_object_path=mesh->object_path.back();
        actors->push_back(std::move(goal));
    }
    return true;
}
// AppendQuidditchBallActors cooks the Snitch on every Quidditch row, row 21 included.

// Quidditch balls: Hub2.Snitch/Bludger/Quaffle (QuidditchPawn,
// an Actor subclass) never enter the character manifest, so the match posed
// them but nothing was drawn (PREPARED_QUIDDITCH ball_draws=0/4): no visible
// snitch to chase. Each placed ball takes its Hub2 class-default Mesh (walking
// the class chain), an import into HPModels/HProps resolved by package and name.
bool AppendQuidditchBallActors(const std::filesystem::path& data_root,const wand::Hp1ActorVisualCensus& census,
    std::vector<wand::Hp1CharacterActor>* actors){
    const auto hub=data_root/"system/Hub2.u";
    const auto table=wand::inspect_hp1_package_link_table(hub);
    if(table.status!=wand::Hp1ProfileStatus::ok)return false;
    for(const auto& a:census.actors){
        const auto cls=AsciiFold(a.qualified_class_name);
        if((cls!="hub2.snitch"&&cls!="hub2.bludger"&&cls!="hub2.quaffle")||!a.location_serialized)continue;
        if(std::ranges::any_of(*actors,[&](const auto& c){return c.actor_reference==a.actor_reference;}))continue;
        std::string name=cls.substr(5);wand::Hp1ClassVisualDefaults defaults;float draw_scale=0;
        for(unsigned depth=0;depth<6&&!name.empty();++depth){
            const auto def=std::ranges::find_if(table.exports,[&](const auto& e){
                return e.qualified_class_name=="Core.Class"&&!e.object_path.empty()&&AsciiFold(e.object_path.back())==name;});
            if(def==table.exports.end())break;
            defaults=wand::inspect_hp1_class_visual_defaults(hub,def->reference);
            if(defaults.status!=wand::Hp1ProfileStatus::ok)break;
            if(!draw_scale&&defaults.draw_scale_serialized)draw_scale=defaults.draw_scale;
            if(defaults.mesh_serialized&&defaults.mesh_object_path.size()>=2)break;
            name=defaults.super_object_path.empty()?std::string{}:AsciiFold(defaults.super_object_path.back());
        }
        if(defaults.status!=wand::Hp1ProfileStatus::ok||!defaults.mesh_serialized||defaults.mesh_object_path.size()<2){
            HPVR_LOGE("[hpvr.quest.quidditch.cast] status=BALL_MESH_UNRESOLVED actor=%s",a.object_name.c_str());return false;}
        const auto& mesh_package=defaults.mesh_object_path.front();const auto mesh_name=AsciiFold(defaults.mesh_object_path.back());
        const auto package=data_root/("system/"+mesh_package+".u");
        const auto mesh_table=wand::inspect_hp1_package_link_table(package);
        const auto mesh=mesh_table.status!=wand::Hp1ProfileStatus::ok?mesh_table.exports.end():std::ranges::find_if(mesh_table.exports,[&](const auto& e){
            return e.qualified_class_name=="Engine.SkeletalMesh"&&!e.object_path.empty()&&AsciiFold(e.object_path.back())==mesh_name;});
        if(mesh==mesh_table.exports.end()){
            HPVR_LOGE("[hpvr.quest.quidditch.cast] status=BALL_MESH_MISSING actor=%s mesh=%s.%s",a.object_name.c_str(),mesh_package.c_str(),mesh_name.c_str());return false;}
        wand::Hp1CharacterActor ball;
        ball.actor_reference=a.actor_reference;ball.class_reference=a.class_reference;ball.actor_slot_index=a.actor_slot_index;
        ball.object_name=a.object_name;ball.qualified_class_name=a.qualified_class_name;
        ball.location_unreal=a.location_unreal;ball.rotation_units=a.rotation_units;
        ball.draw_scale=a.draw_scale_serialized?a.draw_scale:draw_scale>0?draw_scale:1.0F;
        ball.mesh_package=package;ball.mesh_package_name=mesh_package;
        ball.mesh_reference=mesh->reference;ball.mesh_object_path=mesh_package+"."+mesh->object_path.back();
        actors->push_back(std::move(ball));
    }
    return true;
}
// Mesh variants (gameplay_visuals::MeshVariantsFor): each actor's
// replacement mesh is one more cast actor at the same placement, hidden by
// default, with actor_reference MeshVariantReference(actor, slot) and the folded
// mesh path as object_name. Only rows in gameplay_visuals::kMeshVariantRows.
bool AppendMeshVariantActors(const std::filesystem::path& data_root,const wand::Hp1ActorVisualCensus& census,
    std::vector<wand::Hp1CharacterActor>* actors){
    const auto variants=gameplay_visuals::MeshVariantsFor(census);
    if(variants.empty())return true;
    const auto package=data_root/"System/HPModels.u";
    const auto table=wand::inspect_hp1_package_link_table(package);
    if(table.status!=wand::Hp1ProfileStatus::ok){HPVR_LOGE("[hpvr.quest.characters.variant] status=PACKAGE_REJECTED");return false;}
    std::size_t added=0;
    for(const auto& v:variants){
        if(!v.mesh.starts_with("hpmodels."))continue;
        const auto leaf=v.mesh.substr(9);
        const auto mesh=std::ranges::find_if(table.exports,[&](const auto& e){
            return e.qualified_class_name=="Engine.SkeletalMesh"&&!e.object_path.empty()&&AsciiFold(e.object_path.back())==leaf;});
        const auto source=std::ranges::find(*actors,v.actor,&wand::Hp1CharacterActor::actor_reference);
        if(mesh==table.exports.end()||source==actors->end()){
            HPVR_LOGE("[hpvr.quest.characters.variant] status=REJECTED actor=%d mesh=%s",v.actor,v.mesh.c_str());return false;}
        auto copy=*source;
        copy.actor_reference=gameplay_visuals::MeshVariantReference(v.actor,v.slot);
        copy.object_name=v.mesh;copy.mesh_package=package;copy.mesh_package_name="HPModels";
        copy.mesh_reference=mesh->reference;copy.mesh_object_path=mesh->object_path.back();copy.skins.clear();
        copy.hidden_by_default=true;
        actors->push_back(std::move(copy));++added;
    }
    HPVR_LOGI("[hpvr.quest.characters.variant] status=READY variants=%zu",added);
    return true;
}
// Gameplay object meshes (gameplay_visuals::GameplayMeshesFor): the
// pool draws of a simulated object's retail SkeletalMesh, hidden by default at
// the anchor's placement. DrawScale: the anchor's own for its own slot-0 class
// (the placed ThrownRemembrall), otherwise the cast class default (Hub2.u).
bool AppendGameplayMeshActors(const std::filesystem::path& data_root,unsigned map_id,const wand::Hp1ActorVisualCensus& census,
    std::vector<wand::Hp1CharacterActor>* actors){
    const auto pools=gameplay_visuals::GameplayMeshesFor(map_id,census);
    if(pools.empty()){HPVR_LOGE("[hpvr.quest.characters.gameplay_mesh] status=ANCHOR_REJECTED map=%u",map_id);return false;}
    std::map<std::string,wand::Hp1PackageLinkTable> tables;
    const auto table_for=[&](std::string_view file)->const wand::Hp1PackageLinkTable*{
        const auto path=(data_root/"System"/std::string(file)).string();
        auto found=tables.find(path);
        if(found==tables.end())found=tables.emplace(path,wand::inspect_hp1_package_link_table(path)).first;
        return found->second.status==wand::Hp1ProfileStatus::ok?&found->second:nullptr;
    };
    const auto class_scale=[&](std::string_view qualified)->float{
        const auto dot=qualified.find('.');if(dot==std::string_view::npos)return 1.0F;
        const auto file=std::string(qualified.substr(0,dot))+".u";const auto leaf=AsciiFold(std::string(qualified.substr(dot+1)));
        const auto* table=table_for(file);if(!table)return 1.0F;
        const auto def=std::ranges::find_if(table->exports,[&](const auto& e){
            return e.qualified_class_name=="Core.Class"&&!e.object_path.empty()&&AsciiFold(e.object_path.back())==leaf;});
        if(def==table->exports.end())return 1.0F;
        const auto defaults=wand::inspect_hp1_class_visual_defaults((data_root/"System"/file).string(),def->reference);
        return defaults.status==wand::Hp1ProfileStatus::ok&&defaults.draw_scale_serialized&&defaults.draw_scale>0?defaults.draw_scale:1.0F;
    };
    for(const auto& pool:pools){
        const auto& g=*pool.mesh;
        const auto* table=table_for(g.package);
        const auto anchor=std::ranges::find(census.actors,pool.anchor,&wand::Hp1ActorVisual::actor_reference);
        const wand::Hp1PackageExport* mesh=nullptr;
        if(table)for(const auto& e:table->exports)
            if(e.qualified_class_name=="Engine.SkeletalMesh"&&!e.object_path.empty()&&AsciiFold(e.object_path.back())==g.mesh){mesh=&e;break;}
        if(!mesh||anchor==census.actors.end()){
            HPVR_LOGE("[hpvr.quest.characters.gameplay_mesh] status=REJECTED mesh=%.*s",static_cast<int>(g.mesh.size()),g.mesh.data());return false;}
        const bool own_class=AsciiFold(anchor->qualified_class_name)==AsciiFold(std::string(g.cast_class));
        wand::Hp1CharacterActor actor;
        actor.actor_reference=pool.reference;actor.class_reference=anchor->class_reference;actor.actor_slot_index=anchor->actor_slot_index;
        actor.object_name=std::string(g.cast_class)+"."+std::string(g.mesh);actor.qualified_class_name=std::string(g.cast_class);
        actor.location_unreal=anchor->location_unreal;actor.rotation_units=anchor->rotation_units;
        actor.draw_scale=own_class&&anchor->draw_scale_serialized&&anchor->draw_scale>0?anchor->draw_scale:class_scale(g.cast_class);
        actor.mesh_package=data_root/"System"/std::string(g.package);
        actor.mesh_package_name=std::string(g.package.substr(0,g.package.find('.')));
        actor.mesh_reference=mesh->reference;actor.mesh_object_path=mesh->object_path.back();
        actor.hidden_by_default=true;
        if(pool.reference==gameplay_visuals::MeshVariantReference(pool.anchor,g.first_slot))
            HPVR_LOGI("[hpvr.quest.characters.gameplay_mesh] pool=%.*s mesh_ref=%d count=%u draw_scale=%.3f",
                static_cast<int>(g.cast_class.size()),g.cast_class.data(),mesh->reference,g.count,actor.draw_scale);
        actors->push_back(std::move(actor));
    }
    HPVR_LOGI("[hpvr.quest.characters.gameplay_mesh] status=READY map=%u draws=%zu",map_id,pools.size());
    return true;
}

// idle and hover loops whose pose changes slowly.
// Names here are the authored (folded) sequence names, before the cook renames
// an actor's idle to "breathe"; that rename can pick a fast loop.
bool IsHalfRateIdleClip(std::string_view name){
    constexpr std::array<std::string_view,9> idles{"breathe","breath","idle","idleslow","idlefast","hover","hover_idle","breathebento","idleonback"};
    return std::ranges::find(idles,name)!=idles.end();
}
// Classes whose loops always bake at 30 Hz: the player's own broom body (seen up
// close in first person, quest_broom_avatar.inl) and the fast flying pawns.
bool IsFullRateIdleClass(std::string_view cls){
    constexpr std::array<std::string_view,4> classes{"harrypotter.broomharry","hub5.flyingkey","hub2.snitch","hub2.bludger"};
    return std::ranges::find(classes,cls)!=classes.end();
}
bool IsClassroomActor(std::int32_t ref){
    constexpr std::array<std::int32_t,7> roster{2279,2244,3468,3466,3455,2784,2780};
    return std::ranges::find(roster,ref)!=roster.end();
}
// (quest_hogfront2_scene.inl).
bool FindHogFront2CastFloor(const std::vector<CollisionTriangle>&,const std::array<float,3>&,const std::string&,float*);
// Fluffy.PostBeginPlay: Heads[i].SetLocation(BonePos('Dummy18'/'Dummy09'/'Dummy22')).
// Bones sampled at bodybreath frame 0 (the load pose) and taken through the UE1
// mesh frame ((bone-Origin)*Scale*DrawScale, RotOrigin must be zero) into
// body-local {forward,right,up} uu; the scene adapter adds PrePivot.
bool FluffyBoneSockets(const wand::Hp1SkeletalSkin& skin,const wand::Hp1Animation& animation,float draw_scale,CharacterDraw& draw){
    const auto& mesh=skin.census;
    if(mesh.rotation_origin!=std::array<std::int32_t,3>{}||!std::isfinite(draw_scale)||draw_scale<=0)return false;
    const auto sequence=std::ranges::find_if(animation.sequences,[](const auto& s){return AsciiFold(s.name)=="bodybreath";});
    if(sequence==animation.sequences.end())return false;
    const auto pose=wand::sample_hp1_skeletal_animation(skin,animation,static_cast<std::size_t>(sequence-animation.sequences.begin()),0);
    if(pose.status!=wand::Hp1ProfileStatus::ok||pose.bone_positions.size()!=skin.bones.size())return false;
    draw.bone_sockets.clear();
    for(const auto name:{"dummy18","dummy09","dummy22"}){
        const auto bone=std::ranges::find_if(skin.bones,[&](const auto& b){return AsciiFold(b.name)==name;});
        if(bone==skin.bones.end())return false;
        const auto& p=pose.bone_positions[static_cast<std::size_t>(bone-skin.bones.begin())];
        const std::array<float,3> local{(p.x-mesh.mesh_origin.x)*mesh.mesh_scale.x*draw_scale,
            (p.y-mesh.mesh_origin.y)*mesh.mesh_scale.y*draw_scale,(p.z-mesh.mesh_origin.z)*mesh.mesh_scale.z*draw_scale};
        if(!std::ranges::all_of(local,[](float v){return std::isfinite(v);}))return false;
        draw.bone_sockets.emplace_back(name,local);
    }
    // AttackRearFinish/AttackDamage (fullatttack*), SoundBark (fullbark), SoundGrowl (fullgrowl).
    draw.anim_notifies.clear();
    for(const auto& s:animation.sequences){
        const auto clip=AsciiFold(s.name);
        if(std::ranges::find(fluffy_level::Clips(),clip)==fluffy_level::Clips().end())continue;
        for(const auto& [time,function]:s.notifies)if(draw.anim_notifies.size()<64)draw.anim_notifies.emplace_back(clip+":"+AsciiFold(function),time);
    }
    return true;
}
#include "quest_mesh_variants.inl"  // TriggerChangeActorMesh variant draws
bool LoadOwnedCharacters(
    const std::filesystem::path& data_root,
    const std::filesystem::path& map_package,
    const hpvr_hp1_player_start_report& player_start,
    const float player_start_yaw,
    const std::uint32_t map_texture_layers,
    const std::vector<GpuVertex>& map_vertices,
    const std::uint32_t map_vertex_count,
    const std::vector<SceneLight>& lights,
    std::vector<GpuVertex>* const vertices,
    std::vector<std::uint8_t>* const texture_rgba8,
    std::uint32_t* const texture_layers,
    std::uint32_t* const character_frame_vertex_count,
    std::uint32_t* const animation_frame_count,
    std::vector<CharacterDraw>* const draws,
    QuestSpellTargets* const spell_targets,std::vector<SpellTargetDescriptor>* target_descriptors=nullptr,
    const std::vector<CollisionTriangle>* grounding_collision=nullptr) {
    const auto census = wand::inspect_hp1_actor_visuals(map_package);
    ChildSystem children;
    const bool tutorial=AsciiFold(map_package.stem().string())=="lev_tut1";
    if (tutorial&&!LoadChildSystem(census, player_start, player_start_yaw, &children)) return false;
    // Hub5.FlyingKey (Snitch) and HProps.RememberallBroom are
    // not baseChar: admit non-character skeletal actors on map 26; the cast
    // filter below still decides which of them are drawn.
    const auto manifest = wand::build_hp1_character_manifest(
        data_root, map_package, 0, children.prototypes,
        AsciiFold(map_package.stem().string())==flykeys::kFlyKeysStem);
    if (manifest.status != wand::Hp1ProfileStatus::ok) return false;
    auto manifest_actors = manifest.actors;
    // Hub5.FlyingKey's class chain (Snitch, scripted) does not
    // resolve in the manifest pass, so the placed key is added with its class
    // default mesh HPModels.skflyingkeyMesh and DrawScale 2.
    if(AsciiFold(map_package.stem().string())==flykeys::kFlyKeysStem&&std::ranges::none_of(manifest_actors,[](const auto& a){return AsciiFold(a.qualified_class_name)=="hub5.flyingkey";})){
        const auto models=data_root/"System/HPModels.u";
        const auto table=wand::inspect_hp1_package_link_table(models);
        const auto mesh=std::ranges::find_if(table.exports,[](const auto& e){
            return AsciiFold(e.qualified_class_name)=="engine.skeletalmesh"&&!e.object_path.empty()&&AsciiFold(e.object_path.back())=="skflyingkeymesh";});
        for(const auto& a:census.actors)if(AsciiFold(a.qualified_class_name)=="hub5.flyingkey"&&a.location_serialized&&mesh!=table.exports.end()){
            wand::Hp1CharacterActor key{a.actor_reference,a.class_reference,a.actor_slot_index,a.object_name,a.qualified_class_name,
                a.location_unreal,a.rotation_units,a.draw_scale_serialized?a.draw_scale:2.0F,models,"HPModels",mesh->reference,"HPModels.skflyingkeyMesh",{}};
            manifest_actors.push_back(std::move(key));
        }
    }
    // kMapBushWitherMesh: one hidden SpikyBushNoThorns draw per placed
    // Hub2.SpikyBush (same Location/Rotation/DrawScale, HPModels no-thorns mesh),
    // shown by PoseCreatures once KillMaimDestroy ran (quest_bush_wither.h).
    if(const auto* row=FindQuestMapByStem(map_package.filename().string());row&&CooksBushWitherMesh(row->id)){
        std::vector<wand::Hp1CharacterActor> withers;
        for(const auto& a:manifest_actors){
            if(AsciiFold(a.qualified_class_name)!=bush_wither::kBushClass)continue;
            const auto table=wand::inspect_hp1_package_link_table(a.mesh_package);
            const auto mesh=std::ranges::find_if(table.exports,[](const auto& e){
                return AsciiFold(e.qualified_class_name)=="engine.skeletalmesh"&&!e.object_path.empty()&&AsciiFold(e.object_path.back())==bush_wither::kNoThornsMesh;});
            if(mesh==table.exports.end()){HPVR_LOGE("[hpvr.quest.characters] status=WITHER_MESH_MISSING actor=%s",a.object_name.c_str());return false;}
            auto variant=a;variant.actor_reference=bush_wither::VariantReference(a.actor_reference);
            variant.object_name=a.object_name+"_nothorns";variant.qualified_class_name=std::string(bush_wither::kNoThornsClass);
            variant.mesh_reference=mesh->reference;variant.mesh_object_path=std::string(bush_wither::kNoThornsMeshPath);
            variant.skins.clear();variant.hidden_by_default=true;
            withers.push_back(std::move(variant));
        }
        manifest_actors.insert(manifest_actors.end(),withers.begin(),withers.end());
    }
    if(const auto* row=FindQuestMapByStem(map_package.filename().string());row&&CooksActorMeshSwaps(row->id)&&
       !AppendMeshSwapVariants(data_root,census,&manifest_actors))return false;
    auto actors = manifest_actors; // copy: quidditch maps append the QuidGoal hoops
    IntroCutscene intro;
    const bool flying_lesson=AsciiFold(map_package.stem().string())=="lev_tut2";
    const bool charms_lesson=AsciiFold(map_package.stem().string())=="lev_tut3";
    const bool hogwarts_return=AsciiFold(map_package.stem().string())=="lev_tut3b";
    const auto* package_map=FindQuestMapByStem(map_package.filename().string());
    const bool arena_peeves=!hogwarts_return&&package_map&&HasLumosChallengeRules(package_map->id);  // Lev3_Lumos tut3Peeves cast + clips
    const bool hogwarts_grounds=package_map&&HasGroundsRuntime(package_map->id);
    const bool generic_cast=package_map&&UsesGenericCast(package_map->id);
    const unsigned grounds_map=package_map?package_map->id:0U; // HF2 cast floor fallback
    const bool remembrall_chase=package_map&&IsRemembrallChase(package_map->id);
    // Creature cast and clips for Lev2_Fire2 (Forest Edge), by campaign row.
    const bool forest_edge=package_map&&package_map->id==fire2::kMapId;
    const bool fire1_cast_map=package_map&&HasFire1Runtime(package_map->id);
    const bool quidditch_map=package_map&&HasQuidditchMatch(package_map->id);
    // CutScene5 is the bLevelLoadStarts walk-in.
    const bool predungeon_map=predungeon::IsPreDungeonStem(AsciiFold(map_package.stem().string()));
    // Lev2_Quid1 (13) and Lev3_Quid2 (21) share one Quidditch cook rule set : QuidGoal hoops, the
    // clips of both maps, the serialized-anim scan, the cast and the no-floor-snap pawns.
    const bool dungeon_map=package_map&&HasDungeonRuntime(package_map->id);
    // Baron maps (Lev3_DungeonB) cast the Bloody Baron, CutSnape and the Lumos gargoyles.
    const bool dungeon_cast_map=generic_cast&&!dungeon_map&&/* map 17 owns its Baron (dungeon::Runtime) */std::ranges::any_of(census.actors,[](const auto& a){return AsciiFold(a.qualified_class_name)=="hub3.bloodybaron";});
    const bool troll_chapter=package_map&&HasTrollChapter(package_map->id);
    const bool sneak_map=package_map&&IsSneakQuestMap(package_map->id);
    const bool fluffy_map=package_map&&HasFluffyBoss(package_map->id); // campaign-row flag
    const bool snare_room=package_map&&HasSnareRoom(package_map->id);
    const bool flying_keys=AsciiFold(map_package.stem().string())==flykeys::kFlyKeysStem;
    const bool chess_map=package_map&&HasChessBoard(package_map->id);
    const bool finale_map=package_map&&HasFinaleRuntime(package_map->id);
    const bool ending_map=package_map&&HasEndingScene(package_map->id); // Snapes_Office
    const bool preview_cook=package_map&&HasDeveloperPreviewRules(package_map->id); // Idle bake rate. By the flag, so a row that ships with HPVR_SHIP_CAMPAIGN keeps its cook bytes and CookRevision.
    if(quidditch_map&&!AppendQuidGoalActors(data_root,census,&actors))return false; // every Quidditch row
    if(quidditch_map&&!AppendQuidditchBallActors(data_root,census,&actors))return false; // Snitch, Bludgers, Quaffle; also row 21's Snitch
    // one SpikyBushNoThorns owner per row: a kMapBushWitherMesh row (Lev2_Inc_B, a hidden NoThorns draw +
    // KillMaimDestroy 'wither') does not also cook the variant draw.
    if(package_map&&gameplay_visuals::CooksMeshVariants(package_map->id)&&!CooksBushWitherMesh(package_map->id)&&
       !AppendMeshVariantActors(data_root,census,&actors))return false;
    const bool gameplay_meshes=package_map&&gameplay_visuals::CooksGameplayMeshes(package_map->id);  // Bludger / Remembrall pools
    if(gameplay_meshes&&!AppendGameplayMeshActors(data_root,package_map->id,census,&actors))return false;
    if (!LoadIntroCutscene(census, player_start, player_start_yaw, &intro,tutorial?"cutscene4":flying_lesson?"cutscene10":(hogwarts_return||grounds_map==kHogwartsFront3MapId)?"cutscene1":predungeon_map?"cutscene5":"cutscene0",tutorial)) return false; // HF3 opens with CutScene1
    const auto triangles = grounding_collision?*grounding_collision:BuildCollisionTriangles(map_vertices, map_vertex_count);
    std::set<std::string> challenge_clips{"breathe","breath","walk","run","roll","stop","idle","talk1","talk2","float","attack","hit","die","faint","stunned"};
    if(flying_lesson)challenge_clips.insert("hover");
    if(fluffy_map)for(const auto name:fluffy_level::Clips())challenge_clips.emplace(name);
    if(flying_keys)challenge_clips.insert("fly");  // FlyingKey LoopAnim('Fly')
    if(hogwarts_grounds||forest_edge)for(const auto* name:{"idleslow","idlefast","idle2stun","stun2idle","stun","stunned","wakeup","idleangry","lookaround","offyego","talkleft","plot"})challenge_clips.insert(name);  // Forest Edge snails/VT/Hagrid share the grounds clips
    if(hogwarts_return)for(const auto* name:{"grab","scheming","look","attackfloat","throwobject1","throwobject2","shot","fly","hover",
        "strafeleft","straferight","throw","knockback","knockdown","lookdownhall","drop","takeoff"})
        challenge_clips.insert(name);
    // The peeves::Battle clips (ConfigureReturnPeeves) for the Lev3_Lumos arena Peeves.
    if(arena_peeves)for(const auto* name:{"grab","scheming","look","attackfloat","throwobject1","throwobject2"})challenge_clips.insert(name);
    if(charms_lesson)for(const auto* name:{"runattack","runattackbite","knockback","downbreath","downdizzy","look","fidget_1"})challenge_clips.insert(name);
    // Creature and teacher clips of the generic castle maps (Doxie1, DevilsSnare,
    // SpikyBush, VenomousTent1/2 states and the Sprout lesson's 'Incendio').
    if(generic_cast)for(const auto* name:{"hover","hover_to_fly","fly","hover_to_spin","spin","retract","extend","hold","grow","wither",
        "idlefast","idle2stun","stun2idle","stun","stunned","wakeup","incendio","trans2talk","transfromtalk","knockback",
        "runattack","runattackbite","downbreath","downdizzy"})challenge_clips.insert(name); // Tut1Gnome clips baked into the cook.
    // SpellLearnTrigger.TeacherDrawsSpell: a spellLumas lesson's teacher plays 'Lumos'
    // (Lev3_Intro Quirrell; the only Lumos SpellLearnTrigger in the retail campaign).
    if(std::ranges::any_of(census.actors,[](const auto& a){return AsciiFold(a.qualified_class_name)=="hpbase.spelllearntrigger"&&
        std::ranges::any_of(a.serialized_properties,[](const auto& p){return AsciiFold(p.name)=="spell"&&p.object_reference_serialized&&
            !p.object_path.empty()&&charms::TeacherDemonstrationClip(p.object_path.back())=="lumos";});}))challenge_clips.insert("lumos");
    // BroomDraco chase clips (remchase::Chase sets them by name).
    if(remembrall_chase)for(const auto* name:{"fly_forward","look_back","throw_back","taunt","spin_out","bumped","hover_idle"})challenge_clips.insert(name);
    // CutScene1: Draco "Animate Throw_Forward", Harry "Animate Catch"; BroomHarry idles on Hover.
    if(remembrall_chase)for(const auto* name:{"throw_forward","catch","hover"})challenge_clips.insert(name);
    if(forest_edge)for(const auto name:fire2::kCreatureClips)challenge_clips.insert(std::string(name));
    // FireCrab clips (firecrab::Pack::Clip) and the Norbert egg/hatch puppets.
    if(fire1_cast_map)for(const auto* name:{"breath","attack","throwobject2","flipover","idleonback","flipback","walk","shake","hatch"})challenge_clips.insert(name);
    // The director FireCrab's states (quest_creature_fire_crab.h) on creatures-only rows (Lev3_Troll's alcove).
    // skfirecrabMesh has no 'throwobject2' (the script's PlayAnim of it is a no-op), so it is not listed.
    if(package_map&&HasDirectorCreaturesOnly(package_map->id))for(const auto* name:{"attack","flipover","idleonback","flipback"})challenge_clips.insert(name);
    // QuidPlayer role loops and BroomHarry match clips (quest_quid_pawn/match).
    if(quidditch_map)for(const auto* name:{"fly","look","hover","starfish","hold_right","throw_right","catch_right","catch","miss","bump","fall",
        "hit_small","hit_big"/*QuidPlayer.Touch*/})
        challenge_clips.insert(name);
    if(quidditch_map)challenge_clips.insert("flap"); // Snitch.PostBeginPlay LoopAnim('Flap')
    // HarryPotter.gargoyle red -> change2green -> green.
    const bool lumos_gargoyles=std::ranges::any_of(census.actors,[](const auto& a){return AsciiFold(a.qualified_class_name)==gargoyle::kClass;});
    if(lumos_gargoyles)for(const auto name:{gargoyle::kRedClip,gargoyle::kChangeClip,gargoyle::kGreenClip})challenge_clips.insert(std::string(name));
    // Gnome ambush, peephole and patrol clips.
    if(predungeon_map)for(const auto* name:{"runnormal","runattack","runattackbite","sidestep","tauntass","look","look2","scratch","knockback","downbreath","downdizzy","fidget_1","trot","plot","wcardcast","wcardreact",
        "tauntjump"/*Tut1Gnome waitforAttack 1-in-3 jump (cook 47)*/})
        challenge_clips.insert(name);
    // Snape lesson/patrol pauses, bridge collapse (Harry), Baron idle and stun.
    if(dungeon_map)for(const auto* name:{"look3","onground","getup","talk_loop","talk_negative","look_around","reaction2harry","float"})
        challenge_clips.insert(name);
    if(dungeon_cast_map)for(const auto* name:{"reaction2harry","red","change2green","green"})challenge_clips.insert(name);
    // BossTrollChase / BathroomTroll / BathroomRon / BathroomHermione states.
    if(troll_chapter)for(const auto* name:{"roar","swing","runswing","jumprightstart","jumpright","jumprightend","jumpleftstart","jumpleft",
        "jumpleftend","knockout","knockedout","throw","cast","levitate","release","panic","followme","shiver1","trans2shiver2","shiver2","scared","look"})
        challenge_clips.insert(name);
    if(package_map&&HasTrollChase(package_map->id))challenge_clips.insert("land1");  // BathroomRon.stateHurt PlayAnim('land1') (row 20 cook 3)
    // Quidditch pawns fly; Lev3_Quid2's story casts (Hagrid, Norbert)
    // talk and look around (`lookaound1` is the retail typo).
    if(quidditch_map)for(const auto* name:{"hover","fly","flyfast","talkleft","talkright","bendover","breathebento",
        "lookaround1","lookaround2","lookaound1","sneeze"})challenge_clips.insert(name);
    // BaseSneakActor patrol/run/LookAround/Caught and SneakNorris jump clips.
    if(sneak_map)for(const auto* name:{"breathe","walk","run","talk","sit","stand2jump","jump","jump2stand","lookaround","curse"})challenge_clips.insert(name);
    // QuidPlayer state Fly loops 'Fly' on its ring (Lev4_Sneak quidPlayer1 only).
    if(sneak_map&&std::ranges::any_of(census.actors,[](const auto& a){return AsciiFold(a.qualified_class_name)==sneak_tower::kFlyerClass;}))challenge_clips.insert("fly");
    // SausageRollKidOnAStick Idle1..Idle6 (one per Incendio hit).
    if(snare_room)for(const auto* name:{"idle1","idle2","idle3","idle4","idle5","idle6"})challenge_clips.insert(name);
    // Hub5 chess pieces: idle gestures, advance and Attack.
    if(chess_map)for(const auto* name:{"gesture_left","gesture_right","advance","attack"})challenge_clips.insert(name);
    // BossQuirrel/Voldemort, BossQuirrelFlip, columns and the potion cast.
    if(finale_map)for(const auto* name:{"cast","cast2","walk_b","strafe_r","strafe_l","mad","twisthead","teeter","fall","hit","hurt",
        "roar","death","die","dead","turbanoff","shoot","attack"})challenge_clips.insert(name);
    if(hogwarts_return||hogwarts_grounds||generic_cast||predungeon_map||quidditch_map||flying_keys)for(const auto& a:census.actors)for(const auto& p:a.serialized_properties){  // Ron/Hermione Cut*Anim
        const auto key=AsciiFold(p.name);
        if(p.text_value_serialized&&(key=="cutwalkanim"||key=="walkanimname"||key=="cuttalkanim"||key=="cutidleanim"||key=="idleanimname"||key=="cuttalkstartanim"||key=="cuttalkendanim"||
            (key=="pauseanim"&&(UsesChapterOneRules(grounds_map)/*maps 0-5*/||grounds_map==kLev2IncAMapId||grounds_map==kHogwartsFront2MapId||grounds_map==kHogwartsFront3MapId||predungeon_map)))) // HF2/HF3 and Lev3_PreDungeon; maps 0-6 keep the old rule
            challenge_clips.insert(AsciiFold(p.text_value));
    }
    // baseChar Emotes[] Start/Loop/Stop clips (EMOTE (TalkNEG) -> talk_neg), row 10 only:
    // shipped map 5 keeps its cook revision 88 contents.
    if(hogwarts_grounds/*row 5's prefects, twins and Hagrid author them too*/||fire1_cast_map/* Hagrid's (Wave)/(talkright)/(look)/(offyego) */||grounds_map==kHogwartsFront2MapId||dungeon_map)for(const auto& a:census.actors)for(const auto& e:emotes::CollectEmotes(a))
        for(const auto* clip:{&e.start,&e.loop,&e.stop})if(!clip->empty()&&*clip!="none")challenge_clips.insert(*clip);
    if(!tutorial)for(const auto& a:census.actors)for(const auto& p:a.serialized_properties)
        if(p.text_value_serialized&&AsciiFold(p.name).starts_with("cast")&&AsciiFold(p.text_value).starts_with("animate "))
            challenge_clips.insert(AsciiFold(p.text_value.substr(8)));
    if(flying_lesson||fire1_cast_map/* SETIDLE breathebentO/break/lookaround */)for(const auto& a:census.actors)for(const auto& p:a.serialized_properties){
        const auto command=AsciiFold(p.text_value);
        if(p.text_value_serialized&&AsciiFold(p.name).starts_with("cast")&&
            (command.starts_with("setidle ")||command.starts_with("setwalk ")))challenge_clips.insert(command.substr(8));
    }
    // SpellLearnTrigger teachers of the chapter-2/3 lesson rows (6, 14) also cook the
    // clips the lesson poses: talk_pos / talk_neg (state Draw) and their TeacherDrawsSpell clip.
    std::map<std::int32_t,std::string> lesson_teachers;
    if(package_map&&HasWalkingSpellLesson(package_map->id)&&(!UsesChapterOneRules(package_map->id)||charms_lesson/*Hermione and Flitwick*/))
        for(const auto& a:census.actors)if(AsciiFold(a.qualified_class_name)=="hpbase.spelllearntrigger"){
            std::int32_t teacher=0;std::string spell;
            for(const auto& p:a.serialized_properties){const auto key=AsciiFold(p.name);
                if(key=="teacher"&&p.object_reference_serialized)teacher=p.object_reference;
                if(key=="spell"&&p.object_reference_serialized&&!p.object_path.empty())spell=AsciiFold(p.object_path.back());}
            if(teacher>0)lesson_teachers[teacher]=std::string(npcs::TeacherSpellClip(spell));
        }
    std::map<std::int32_t,std::set<std::string>> patrol_clips;  // walker -> walkAnimName, PauseAnim
    if(package_map&&HasAmbientPatrol(package_map->id))if(const auto route=patrol_loop::LoadRoute(census))for(const auto& walker:route->walkers){
        auto& clips=patrol_clips[walker.actor];clips.insert(walker.walk_anim);
        std::set<std::size_t> visited;
        for(auto i=walker.first;i<route->points.size()&&visited.insert(i).second;i=route->points[i].next)
            if(!route->points[i].pause_anim.empty())clips.insert(route->points[i].pause_anim);
    }
    for(const auto& spawner:census.actors)if(!patrol_clips.empty()&&AsciiFold(spawner.qualified_class_name)=="hpbase.triggerspwnbschronppnt")  // passing students run
        for(const auto& actor:census.actors)if(patrol_clips.contains(actor.actor_reference)&&PassingStudentClass(spawner,actor.qualified_class_name)){
            patrol_clips[actor.actor_reference].insert("run");break;}
    std::vector<SpellTargetDescriptor> targets;
    draws->clear();
    std::uint32_t next_layer = map_texture_layers;
    std::map<std::vector<std::uint8_t>,std::uint32_t> skin_layers;
    // A map with a scene texture-layer budget cooks
    // its background extras (no cutscene casts them, no Event, not a merchant,
    // not Harry/teacher/gnome/gargoyle) last and only while new skin layers
    // still fit; shared skins cost nothing and are always kept.
    const unsigned layer_budget=package_map?SceneTextureLayerBudget(package_map->id):0;
    std::set<std::int32_t> scene_cast;
    if(layer_budget)for(const auto& a:census.actors)if(AsciiFold(a.qualified_class_name)=="hpbase.cutscene")
        for(const auto& p:a.serialized_properties)
            if(AsciiFold(p.name)=="cast"&&p.object_reference_serialized&&p.object_reference>0)scene_cast.insert(p.object_reference);
    const auto background_student=[&](const auto& actor){
        const auto cls=AsciiFold(actor.qualified_class_name);
        if(!layer_budget||scene_cast.contains(actor.actor_reference))return false;
        for(const auto* story:{"harrypotter.harry","harrypotter.broomharry","tut1.tut1quirrell","tut1.tut1gnome","tut1.flipbarrel",
            "tut1.cutharry","harrypotter.nhnick"})if(cls==story)return false;
        if(cls==gargoyle::kClass)return false;
        const auto source=std::ranges::find(census.actors,actor.actor_reference,&wand::Hp1ActorVisual::actor_reference);
        if(source==census.actors.end()||!AsciiFold(source->event).empty())return false;
        return std::ranges::none_of(source->serialized_properties,[](const auto& p){
            return AsciiFold(p.name)=="merchant"&&p.boolean_value_serialized&&p.boolean_value;});
    };
    auto budget_order=actors;
    if(layer_budget)std::ranges::stable_partition(budget_order,[&](const auto& actor){return !background_student(actor);});
    std::size_t students_left_out=0;
    const auto predungeon_parked=predungeon_map?level_scan::ParkedCharacters(census):std::vector<std::int32_t>{};
    for (const auto& actor : budget_order) {
        // Cast only: Harry is drawn in the theatrical intro, hidden in play.
        const bool child = actor.actor_reference >= 0x10000000&&!bush_wither::IsVariantReference(actor.actor_reference)
            &&!gameplay_visuals::IsMeshVariantReference(actor.actor_reference);  // variants are drawn
        const auto cls=AsciiFold(actor.qualified_class_name);
        const bool apparition=tutorial?actor.actor_reference==3148:cls=="harrypotter.nhnick";
        const bool ghost=(tutorial&&actor.actor_reference==2968)||apparition||((hogwarts_return||arena_peeves)&&cls=="tut3.tut3peeves")||
            ((dungeon_map||dungeon_cast_map)&&cls=="hub3.bloodybaron");  // translucent Baron (ghost pipeline) also Director maps
        const bool classroom=tutorial&&IsClassroomActor(actor.actor_reference);
        const bool story_cast=ghost||classroom||actor.actor_reference==1510||actor.actor_reference==1627||actor.actor_reference==1538||
            actor.actor_reference==1618||actor.actor_reference==1296||actor.actor_reference==777;
        const bool ron_cast=actor.actor_reference==1348 || actor.actor_reference==1396 || actor.actor_reference==1390 ||
            actor.actor_reference==1329 || actor.actor_reference==1326;
        if (tutorial&&!child && !ron_cast && !story_cast && std::ranges::none_of(intro.tracks, [&actor](const auto& track) {
                return !track.camera && track.actor_reference == actor.actor_reference;
            })) continue;
        const bool broom_cast=cls=="harrypotter.broomharry"||cls=="tut2.broomhooch"||
            (remembrall_chase&&cls=="hub2.broomdraco")||
            (gameplay_meshes&&gameplay_visuals::IsMeshVariantReference(actor.actor_reference))||  // airborne pools, no floor snap
            (quidditch_map&&(cls=="harrypotter.quidplayer"||cls=="hub2.snitch"||cls=="hub2.bludger"||cls=="hub2.quaffle"||
                cls=="hpmodels.quidgoal"))|| // flying pawns, players and the skeletal goal posts
            (flying_keys&&cls=="hub5.flyingkey");  // airborne, no floor snap
        // the intro cast (AngryKey is DrawType None and stays out).
        // HProps.RememberallBroom stays out: its HProps.u mesh 1479
        // animation has an invalid track map for the skeletal sampler.
        const bool flykeys_cast=flying_keys&&(cls=="tut1.tut1ron"||cls=="tut1.tut1hermione");
        const bool flying_scene_cast=flying_lesson&&std::ranges::any_of(intro.tracks,[&](const auto& t){return !t.camera&&t.actor_reference==actor.actor_reference;});
        // Skeletal finale cast only; bottles and columns are challenge props.
        const bool finale_cast=finale_map&&(cls=="hub5.bossquirrel"||cls=="hub5.bossquirrelflip"||cls=="hub5.cutpotionharry"||
            cls=="tut3.tut3hermione"||cls=="tut1.tut1dumbledore");
        // Snapes_Office: Snape and George (Fred is a grounds_cast class).
        const bool ending_cast=ending_map&&(cls=="tut1.cutsnape"||cls=="harrypotter.george");
        const bool grounds_cast=((hogwarts_grounds||generic_cast)&&(cls.starts_with("hub2.")||cls.starts_with("hog2.")||cls=="tut1.tut1fred"||cls=="tut1.tut1george"||cls=="tut1.tut1hermione"))||
            (forest_edge&&fire2::IsCreatureClass(cls));
        // Later castle maps place the same story NPC classes: the washroom cast; PreTroll's holding-room
        // NPCs are never seen.
        const bool troll_cast=troll_chapter&&cls.starts_with("hub3.");
        if(troll_chapter&&IsPreTrollMap(package_map->id)&&(cls.starts_with("harrypotter.gen_")||cls=="hub2.h2crabbe"||cls=="hub2.h2goyle"))continue;
        const bool chess_cast=chess_map&&chess::PieceClass(cls).has_value();
        const bool story_npc=chess_cast||(generic_cast&&((snare_room&&(cls=="harrypotter.ron"||cls=="harrypotter.hermione"))/*CutScene2 cast*/||cls=="tut1.tut1ron"||cls=="tut3.tut3malfoy"||cls=="hub2.h2sprout"||
            cls=="tut1.tut1mcgonagall"|| // HF3 CutScene1 McGonagall
            cls.starts_with("harrypotter.gen_fem_")||cls.starts_with("harrypotter.gen_male_")||
            // Lev2_Inc_A classmates (skronclassMesh etc.).
            cls=="harrypotter.ronclass"||cls=="harrypotter.hermioneclass"||cls=="harrypotter.nevilleclass"));
        const bool return_cast=hogwarts_return&&(cls.starts_with("hub2.")||cls=="tut3.tut3peeves"||
            cls=="harrypotter.bossrailmove"||cls=="harrypotter.hedwig"||cls=="tut1.tut1fred"||cls=="tut1.tut1george"||
            cls.starts_with("harrypotter.gen_fem_")||cls.starts_with("harrypotter.gen_male_"));
        const bool classroom_pair=charms_lesson&&(cls=="harrypotter.e3draco"||cls=="harrypotter.e3crabbe");  // LoopAnim lookdownhall
        const bool story_extra=layer_budget&&(cls=="hog1.h202draco"||cls=="hub2.h2neville"||cls=="hub2.h2crabbe"||cls=="hub2.h2goyle");
        const bool objects_cast=classroom_pair||story_extra||(layer_budget&&background_student(actor));
        const bool charms_cast=charms_lesson&&(classroom_pair||cls.find("hermione")!=std::string::npos||cls.find("flitwick")!=std::string::npos||
            cls.rfind("harrypotter.gen_fem_",0)==0||cls.rfind("harrypotter.gen_male_",0)==0);
        // Listed cast minus the designer-parked pawns.
        if(predungeon_map&&std::ranges::find(predungeon_parked,actor.actor_reference)!=predungeon_parked.end())continue;
        const bool predungeon_cast=predungeon_map&&predungeon::CastClassAllowed(cls);
        const bool fire1_cast=fire1_cast_map&&(cls=="harrypotter.boulder"||cls=="hpbase.fireseedplant"||
            cls=="hprops.flute"||cls=="harrypotter.pig"||cls=="harrypotter.goat");  // flute, hut animals
        // HarryPotter.pig / Goat on chapter-2/3 generic-cast rows (Lev2_fire1; Lev2_Fire2 admits its pigs above).
        // Each cooks only the clips its state code plays (npcs::ScriptClips), so map 11 keeps its cook.
        // On row 12 both gates admit the hut animals (cast and state code): an OR, clips add up.
        const auto ambient_script=generic_cast&&!UsesChapterOneRules(grounds_map)?npcs::AnimalScriptForClass(cls):std::nullopt;
        // Lev3_Dungeon cast: Snape, Ron and the Bloody Baron.
        // Baron maps: Baron, CutSnape, gargoyles. the two gates are exclusive.
        const bool dungeon_cast=(dungeon_map&&(cls=="tut1.cutsnape"||cls=="hog1.h202ron"||cls=="hub3.bloodybaron"))||
            (dungeon_cast_map&&(cls=="hub3.bloodybaron"||cls=="tut1.cutsnape"||cls=="harrypotter.gargoyle"));
        // Quidditch match pawns (players, snitch, bludgers, quaffle,
        // crowds) and the Lev3_Quid2 story casts the match/cutscenes pose.
        const bool quidditch_cast=quidditch_map&&(cls=="harrypotter.quidplayer"||cls.starts_with("hub2.")||cls=="harrypotter.hagrid"||cls=="hpmodels.quidgoal");
        const bool lumos_cast=cls==gargoyle::kClass||(arena_peeves&&cls=="tut3.tut3peeves");  // Lumos; arena Peeves
        // a budgeted map draws the CutSnape its cutscenes cast (Lev3_Intro CutScene5:
        // Snape limps out of the forbidden corridor). It is scene cast, so never a background extra.
        const bool budget_snape_cast=layer_budget&&cls=="tut1.cutsnape"&&scene_cast.contains(actor.actor_reference);
        // Filch (skfilchlanternMesh), Mrs Norris, cutscene Peeves and the cloaked player pawn.
        const bool sneak_cast=sneak_map&&(cls=="hub4.sneakfilch"||cls=="hub4.sneaknorris"||cls=="hub4.hub4peeves"||cls=="hub4.invisibleharry"||
            sneak_tower::IsTowerCastClass(cls)||  // CutScene17 puppets (Percy x2, Norbert, rider) and the RoundTheTower flyer
            // Lev4_Sneak2 story cast: the twins (CutScene26/28/29) and Dumbledore (Erised, CutScene13).
            cls=="harrypotter.fred"||cls=="harrypotter.george"||cls=="tut1.tut1dumbledore");
        if(!tutorial&&!story_extra&&!broom_cast&&!flykeys_cast&&!finale_cast&&!ending_cast&&!(fluffy_map&&fluffy_level::IsCastClass(cls))&&!flying_scene_cast&&!charms_cast&&!return_cast&&!grounds_cast&&!lumos_cast&&!predungeon_cast&&!story_npc&&!fire1_cast&&!dungeon_cast&&!troll_cast&&!quidditch_cast&&!sneak_cast&&!budget_snape_cast&&!ambient_script&&cls!="harrypotter.harry"&&cls!="tut1.tut1quirrell"&&cls!="tut1.tut1gnome"&&
           cls!="harrypotter.nhnick"&&cls!="tut1.flipbarrel"&&cls!="tut1.cutharry")continue;
        const auto package = actor.mesh_package.string();
        const auto& object = actor.object_name;
        const auto& class_name = actor.qualified_class_name;
        LoadedCharacterMesh mesh;
        const bool quid_goal=cls=="hpmodels.quidgoal";
        // Lev2_fire1 single-frame HPModels poses (FireSeedPlant, Norbert eggs) leave
        // BoneIndices empty: load the mesh alone and map the tracks below.
        bool fire1_pose=false;
        // HProps.QuidditchQuaffleMesh has a sequence with no track map, which the
        // all-sequence animation query rejects; the ball keeps its mesh and the
        // sampleable-sequence rule below picks its idle (as the QuidGoal hoops do).
        const bool quid_ball=quidditch_map&&(cls=="hub2.snitch"||cls=="hub2.bludger"||cls=="hub2.quaffle");
        const bool gameplay_pool=(gameplay_meshes&&gameplay_visuals::IsMeshVariantReference(actor.actor_reference));
        if (!LoadCharacterMesh(package, actor.mesh_reference, next_layer, &mesh, quid_goal||gameplay_pool)&&
            !(fire1_cast_map&&(fire1_pose=LoadCharacterMesh(package, actor.mesh_reference, next_layer, &mesh, true)))&&  // both fallbacks
            !(quid_ball&&LoadCharacterMesh(package, actor.mesh_reference, next_layer, &mesh, true))) {
            // Lev2_fire1 actors whose HPModels skeletal animation the
            // reader cannot sample ("invalid track map") stay undrawn instead of
            // rejecting the map; fire1::Level and the creature runtime still run them.
            if(finale_cast){HPVR_LOGI("[hpvr.quest.characters] status=FINALE_CAST_SKIPPED actor=%s",object.c_str());continue;}
            if(fire1_cast_map){HPVR_LOGE("[hpvr.quest.characters] status=FIRE1_MESH_SKIPPED actor=%s class=%s",object.c_str(),class_name.c_str());continue;}
            // Lev2_Inc_A classmates import their skins from
            // another package (no cross-package resolver yet): skip, not reject.
            if(story_npc&&(cls=="harrypotter.ronclass"||cls=="harrypotter.hermioneclass"||cls=="harrypotter.nevilleclass")){
                HPVR_LOGI("[hpvr.quest.characters.cast] actor=%s status=SKIPPED_FOREIGN_SKIN",object.c_str());continue;}
            return false;
        }
        for (const auto& override_skin : actor.skins) {
            if (override_skin.material_slot >= mesh.report.texture_layer_count) {
                HPVR_LOGE("[hpvr.quest.characters.skin] status=SLOT_REJECTED actor=%s slot=%zu layers=%u",
                    object.c_str(),override_skin.material_slot,mesh.report.texture_layer_count);return false;
            }
            const bool masked=std::ranges::any_of(mesh.vertices,[&](const auto& v){
                return v.texture_layer==override_skin.material_slot&&(v.polygon_flags&2U)!=0;});
            const auto texture=wand::load_hp1_p8_texture(override_skin.package,override_skin.reference,masked);
            if (texture.status!=wand::Hp1ProfileStatus::ok || texture.mips.empty()) {
                HPVR_LOGE("[hpvr.quest.characters.skin] status=TEXTURE_REJECTED actor=%s error=%s",
                    object.c_str(),texture.error.c_str());return false;
            }
            const auto& mip=texture.mips.front();
            const std::size_t size=HPVR_HP1_SKELETAL_TEXTURE_SIZE;
            for(std::size_t y=0;y<size;++y) for(std::size_t x=0;x<size;++x) {
                const auto src=((y*mip.height/size)*mip.width+x*mip.width/size)*4;
                const auto dst=(override_skin.material_slot*size*size+y*size+x)*4;
                std::copy_n(texture.rgba8.begin()+src,4,mesh.textures.begin()+dst);
            }
        }
        if(const auto cached=skin_layers.find(mesh.textures);cached!=skin_layers.end()){
            mesh.layer_base=cached->second;
        }else if(background_student(actor)&&next_layer+mesh.report.texture_layer_count>layer_budget){
            ++students_left_out;continue;
        }else{
            skin_layers.emplace(mesh.textures,next_layer);
            texture_rgba8->insert(texture_rgba8->end(), mesh.textures.begin(), mesh.textures.end());
            next_layer += mesh.report.texture_layer_count;
        }
        if(next_layer>kMaximumCombinedTextureLayers){HPVR_LOGE("[hpvr.quest.characters] status=LAYERS_REJECTED actor=%s layers=%u",object.c_str(),unsigned(next_layer));return false;}  // diagnosis
        const auto lesson_teacher=lesson_teachers.find(actor.actor_reference);
        const auto skin = wand::load_hp1_skeletal_skin(package, actor.mesh_reference);
        auto animation = wand::load_hp1_animation(package, skin.census.animation_reference); // mutable for QuidGoal
        if (skin.status != wand::Hp1ProfileStatus::ok ||
            animation.status != wand::Hp1ProfileStatus::ok) {
            // name the actor whose skin or animation failed.
            HPVR_LOGE("[hpvr.quest.characters] status=SKIN_OR_ANIMATION_REJECTED actor=%s skin=%s animation=%s",
                object.c_str(),skin.error.c_str(),animation.error.c_str());
            if(finale_cast){HPVR_LOGI("[hpvr.quest.characters] status=FINALE_CAST_SKIPPED actor=%s",object.c_str());continue;}
            return false;
        }
        // QuidGoalMesh's bone 'QuidGoal' has no namesake in
        // QuidGoalAnims ('Torus01'). UE1 links animation tracks to mesh bones by
        // name, so the unlinked bone keeps its reference pose: unlink the track.
        if(quid_goal&&animation.bones.size()==skin.bones.size())
            for(std::size_t b=0;b<skin.bones.size();++b)if(AsciiFold(animation.bones[b].name)!=AsciiFold(skin.bones[b].name)){
                animation.bones[b].name=skin.bones[b].name;
                for(auto& move:animation.moves){move.bone_indices.resize(skin.bones.size(),-1);move.bone_indices[b]=-1;}
            }
        // A move whose BoneIndices is empty but which carries one track per bone
        // animates every bone in order (skeletal MotionChunk with all bones animated).
        if(fire1_pose)for(auto& move:animation.moves)if(move.bone_indices.empty()&&move.tracks.size()==skin.bones.size()){
            move.bone_indices.resize(skin.bones.size());for(std::size_t b=0;b<skin.bones.size();++b)move.bone_indices[b]=static_cast<std::int32_t>(b);}
        if(fire1_pose)HPVR_LOGI("[hpvr.quest.characters] status=FIRE1_STATIC_POSE actor=%s",object.c_str());
        // QuidditchQuaffleAnims' only sequence ('All') carries no tracks: its
        // bone stays unlinked and keeps the reference pose.
        if(quid_ball)for(auto& move:animation.moves)if(move.bone_indices.size()<skin.bones.size())move.bone_indices.resize(skin.bones.size(),-1);
        // RememberAllMesh / QuidditchBludgerMesh: one static frame whose
        // move has an empty BoneIndices and one track per bone; bind the tracks to
        // the bones in order (the names match) so the pose samples.
        if(gameplay_pool&&animation.bones.size()==skin.bones.size())
            for(auto& move:animation.moves)if(move.bone_indices.empty()&&move.tracks.size()==skin.bones.size()){
                bool same=true;
                for(std::size_t b=0;b<skin.bones.size();++b)same=same&&AsciiFold(animation.bones[b].name)==AsciiFold(skin.bones[b].name);
                if(same)for(std::size_t b=0;b<skin.bones.size();++b)move.bone_indices.push_back(static_cast<std::int32_t>(b));
            }
        CharacterDraw draw;
        draw.player=tutorial?actor.actor_reference==kHarryActorReference:cls=="harrypotter.harry"||cls=="harrypotter.broomharry"||cls=="hub4.invisibleharry"||fluffy_level::IsPlayerClass(cls);draw.flying=ghost||(hogwarts_return&&cls=="harrypotter.hedwig");
        draw.child_template = child;
        draw.enabled = (tutorial?(!ron_cast&&!ghost):cls!="tut1.cutharry")&&!actor.hidden_by_default;
        draw.actor_reference = actor.actor_reference;
        draw.object_name = object;
        draw.class_name = mesh_variants::IsReference(actor.actor_reference)?std::string(mesh_variants::kDrawClass):class_name;  // runtimes find casts by class
        draw.vertex_count = static_cast<std::uint32_t>(mesh.vertices.size());
        draw.base_yaw = authored_pose::MeshYaw(player_start_yaw, static_cast<float>(actor.rotation_units[1]));  // every class
        const bool charms_student=(charms_lesson||hogwarts_return)&&(cls.starts_with("harrypotter.gen_fem_")||cls.starts_with("harrypotter.gen_male_"));
        draw.yaw = draw.base_yaw;
        draw.desired_yaw = draw.yaw;
        draw.base_origin = RotateYaw({
            actor.location_unreal.y * kMetersPerUnrealUnit - player_start.position_m[0],
            actor.location_unreal.z * kMetersPerUnrealUnit - player_start.position_m[1],
            -actor.location_unreal.x * kMetersPerUnrealUnit - player_start.position_m[2]}, player_start_yaw);
        float floor = draw.base_origin[1];
        // Doxies fly and tentacula heads ride their roots (PHYS_Rotating): both
        // keep the authored Location instead of being dropped to the floor.
        // Generic-cast maps also keep an actor with no floor under it (the
        // Lev2_Inc_A tree-trunk tentacula over the fall pit) where it was placed.
        bool hovering=generic_cast&&(cls=="hog2.doxie1"||cls=="hog2.venomoustent2"||cls=="hub3.bloodybaron");  // Baron flies
        if(quidditch_cast&&cls!="harrypotter.hagrid")hovering=true; // match pawns fly at their authored height
        if(sneak_map&&sneak_tower::KeepsAuthoredHeight(cls))hovering=true;  // QuidPlayer PHYS_Flying
        // Fluffy and the kids in the snares: retail lowest point; wall-hung tentacula pots: full rotator.
        // A pawn whose Location is its anchor (HeightOf): base_origin is that Location, and
        // the mesh is baked with retail's own offset. Everyone else stands: base_origin is the floor.
        const auto anchored=tutorial||child||gameplay_pool?std::nullopt:authored_pose::HeightOf(cls,PlacedPawnOf(census,actor.actor_reference));
        const bool walking_ghost=IsWalkingGhost(cls);
        if(anchored)hovering=true;
        authored_pose::MeshFrame mesh_frame;(void)MeshFrameOf(skin.census,&mesh_frame);
        const auto anchored_pose=authored_pose::MakeMeshPose(player_start_yaw,authored_pose::KeepsTilt(cls)?
            authored_pose::Rotator{actor.rotation_units[0],actor.rotation_units[1],actor.rotation_units[2]}:
            authored_pose::Rotator{0,actor.rotation_units[1],0},skin.census.rotation_origin);
        const float adjust=anchored?authored_pose::MeshAdjust(*anchored,mesh_frame,mesh.report.bounds_min_m[1],actor.draw_scale,kMetersPerUnrealUnit):0.0F;
        const auto anchored_point=[&](const auto& p){auto local=anchored_pose.Rotate(mesh_frame.Place({p.y*kMetersPerUnrealUnit,
            p.z*kMetersPerUnrealUnit,p.x*kMetersPerUnrealUnit},actor.draw_scale));local[1]+=adjust;return local;};
        if ((!draw.flying||walking_ghost) && !broom_cast && !hovering && !FindPropGroundBelow(triangles, draw.base_origin, &floor) &&
            !(grounds_map==kHogwartsFront2MapId&&FindHogFront2CastFloor(triangles,draw.base_origin,object,&floor))) {
            if(!generic_cast&&!flying_keys){HPVR_LOGE("[hpvr.quest.characters] status=GROUND_REJECTED actor=%s",object.c_str());return false;}  // Win-scene CutHarry3 is placed mid-air
            HPVR_LOGI("[hpvr.quest.characters] status=AUTHORED_HEIGHT actor=%s",object.c_str());hovering=true;
        }
        draw.base_origin[1] = floor;
        float radius = 0.0F, height = 0.0F;
        const auto packed_light = PackAuthoredLighting(
            AddVector(draw.base_origin, {0.0F, 0.8F, 0.0F}), lights);
        auto idle=std::ranges::find_if(animation.sequences,[&](const auto& s){
            const auto name=AsciiFold(s.name);return name=="breathe"||name=="breath"||(apparition&&name=="float")||(!tutorial&&(name=="stop"||name=="idle"));});
        if(classroom_pair){
            const auto look=std::ranges::find_if(animation.sequences,[](const auto& s){return AsciiFold(s.name)=="lookdownhall";});
            if(look==animation.sequences.end()){HPVR_LOGE("[hpvr.quest.characters] status=IDLE_REJECTED actor=%s idle=lookdownhall",object.c_str());return false;}
            idle=look;
        }else if(charms_student||grounds_cast||objects_cast){
            const auto source=std::ranges::find_if(census.actors,[&](const auto& a){return a.actor_reference==actor.actor_reference;});
            const auto authored=source==census.actors.end()?std::string{}:SerializedName(*source,"idleanimname");
            if(!authored.empty()){
                const auto selected=std::ranges::find_if(animation.sequences,[&](const auto& s){return AsciiFold(s.name)==authored;});
                // generic-cast maps keep the class idle when the
                // authored IdleAnimName names no sequence of the mesh.
                if(selected==animation.sequences.end()&&generic_cast)
                    HPVR_LOGI("[hpvr.quest.characters] status=IDLE_ANIM_MISSING actor=%s anim=%s",object.c_str(),authored.c_str());
                else if(selected==animation.sequences.end()){HPVR_LOGE("[hpvr.quest.characters] status=IDLE_REJECTED actor=%s idle=%s",object.c_str(),authored.c_str());return false;}  // diagnosis
                else idle=selected;
            }
        }
        if(idle==animation.sequences.end()&&!tutorial&&!animation.sequences.empty())idle=animation.sequences.begin();
        // A sequence with no usable track map (CutSnape0's authored idle) cannot
        // be the rest pose: take the first sampleable one. Loads that passed before are unchanged.
        // the track map covers the Animation's bones (the sampler maps a mesh with extra
        // bones by name: sknevilleclassMesh); equal to the mesh count on every other cast.
        const auto sampleable=[&](std::size_t i){return i<animation.moves.size()&&animation.moves[i].track_time>0&&
            animation.moves[i].bone_indices.size()==animation.bones.size();};
        // Prefer another rest sequence: sksnapeMesh's one-frame 'Idle' has no track
        // map, and its first sampleable sequence is 'Walk' (Snape marched on the spot and glided).
        if(!tutorial&&idle!=animation.sequences.end()&&!sampleable(static_cast<std::size_t>(idle-animation.sequences.begin())))
            for(std::size_t i=0;i<animation.sequences.size();++i)if(const auto n=AsciiFold(animation.sequences[i].name);(n=="breathe"||n=="breath")&&sampleable(i)){
                idle=animation.sequences.begin()+static_cast<std::ptrdiff_t>(i);break;}
        if(!tutorial&&idle!=animation.sequences.end()&&!sampleable(static_cast<std::size_t>(idle-animation.sequences.begin())))
            for(std::size_t i=0;i<animation.sequences.size();++i)if(sampleable(i)){idle=animation.sequences.begin()+static_cast<std::ptrdiff_t>(i);break;}
        if(idle==animation.sequences.end()){HPVR_LOGE("[hpvr.quest.characters] status=NO_IDLE actor=%s",object.c_str());return false;}  // log
        const auto rest=wand::sample_hp1_skeletal_animation(skin,animation,
            static_cast<std::size_t>(idle-animation.sequences.begin()),0);
        if(rest.status!=wand::Hp1ProfileStatus::ok){HPVR_LOGE("[hpvr.quest.characters] status=REST_POSE_REJECTED actor=%s error=%s",object.c_str(),rest.error.c_str());return false;}  // log
        float rest_floor=std::numeric_limits<float>::infinity();
        for(const auto& v:mesh.vertices){
            if(v.point_index>=rest.points.size())return false;
            rest_floor=std::min(rest_floor,rest.points[v.point_index].z*kMetersPerUnrealUnit*actor.draw_scale);
        }
        if(anchored){  // base_origin stays the Location; `floor` is the drawn rest pose's lowest point
            float lowest=std::numeric_limits<float>::infinity();
            for(const auto& v:mesh.vertices)lowest=std::min(lowest,anchored_point(rest.points[v.point_index])[1]);
            floor=draw.base_origin[1]+lowest;
        }else{
            if(hovering)floor=draw.base_origin[1]+rest_floor;
            draw.base_origin[1]=floor;
        }
        // A generic cast member's own idle (Snail idleslow on
        // Lev3_Troll) is always cooked; a no-op where it was already listed.
        if(grounds_cast&&generic_cast){auto idle_name=AsciiFold(idle->name);challenge_clips.insert(idle_name=="breath"?"breathe":idle_name);}
        std::string own_idle_name;  // a classroom student's IdleAnimName
        if(classroom)if(const auto source=std::ranges::find(census.actors,actor.actor_reference,&wand::Hp1ActorVisual::actor_reference);source!=census.actors.end())own_idle_name=SerializedName(*source,"idleanimname");
        for (std::size_t sequence = 0; sequence < animation.sequences.size(); ++sequence) {
            auto name = AsciiFold(animation.sequences[sequence].name);
            const std::string source_name=name;  // the rate is chosen before any rename
            // gargoyles keep 'red' (their idle) for the reveal state machine.
            if(!tutorial&&!grounds_cast&&!chess_cast/*pieces keep gesture names*/&&AsciiFold(actor.qualified_class_name)!=gargoyle::kClass&&
               sequence==static_cast<std::size_t>(idle-animation.sequences.begin()))name="breathe";
            if(name=="breath")name="breathe"; // Harry's authored idle uses the singular name.
            if(name=="talk")name=std::ranges::any_of(animation.sequences,[](const auto& s){return AsciiFold(s.name)=="talk2";})?"talk1":"talk2";
            if(name=="trot")name="run"; // The twins' authored locomotion clip.
            if(ghost&&name=="float"&&!hogwarts_return&&!arena_peeves&&!dungeon_map&&!dungeon_cast_map)name=apparition?"breathe":"run";  // Director poses 'Float'
            // the ambient script clips and the lesson teacher clips, by authored name, for this actor only.
            const bool npc_clip=(classmates::ScriptForClass(cls)&&classmates::IsScriptClip(source_name))||(ambient_script&&npcs::IsScriptClip(*ambient_script,source_name))||(lesson_teacher!=lesson_teachers.end()&&
                (source_name=="talk_pos"||source_name=="talk_neg"||(!lesson_teacher->second.empty()&&source_name==lesson_teacher->second)));
            // patrol extras cook their walk and PauseAnim clips; a background extra cooks nothing it cannot play.
            const auto patrol=patrol_clips.find(actor.actor_reference);
            const bool patrol_clip=patrol!=patrol_clips.end()&&patrol->second.contains(source_name);
            if(objects_cast&&!patrol_clip&&name!="breathe"&&(classroom_pair||(name!="talk1"&&name!="talk2")))continue;
            if(!tutorial&&!challenge_clips.contains(name)&&!npc_clip&&!patrol_clip&&!(fire1_cast_map&&grounds_cast&&name==AsciiFold(idle->name)))continue;  // authored idle (Snail idleslow)
            if(!tutorial&&draw.clips.contains(name))continue;
            const bool own_idle=classroom&&own_idle_name==name;  // two students fidget / look
            if(classroom&&name!="breathe"&&!own_idle)continue;
            if (child && name != "breathe" && name != "walk" && name != "run") continue;
            if (tutorial&&!child&&!own_idle && name != "breathe" && name != "walk" && name != "run" &&
                name != "look2" && name != "scratch" && name != "adjustglasses" && name != "talk1" &&
                name != "talk2" && name != "trans2talk2" &&
                name != "transfromtalk2" && name != "look" && name!="sweep"&&name!="snicker"&&name!="intro1"&&name!="intro2"&&name!="wcardcast"&&name!="wcardreact"&&
                !(ghost&&(name=="grab"||name=="scheming"||name=="seeharry")/*tut1Peeves taunt*/)&&
                !(name=="plot"&&(actor.actor_reference==1329||actor.actor_reference==1326))/*CutScene2*/) continue;
            if (sequence >= animation.moves.size()) return false;
            if(!tutorial&&!sampleable(sequence))continue;  // unusable track map
            const float duration = animation.moves[sequence].track_time;
            if (!(duration > 0.0F)) continue;
            // developer-preview rows bake their idle loops at
            // 15 Hz instead of 30. Playback indexes frames by duration, so only the
            // pose step changes. Shipped maps 0-5 keep 30 Hz (their cooks are unchanged).
            // The rate follows the authored sequence name, not the cooked one: the idle
            // rename above can turn a fast loop (FlyingKey 'Fly') into "breathe".
            const float bake_hz=preview_cook&&IsHalfRateIdleClip(source_name)&&!IsFullRateIdleClass(cls)?15.0F:30.0F;
            const auto clip_frames = static_cast<std::uint32_t>(
                std::clamp(std::ceil(duration * bake_hz), 2.0F, 512.0F));
            CharacterClip clip{static_cast<std::uint32_t>(vertices->size()), duration, clip_frames};
            for (std::uint32_t frame = 0; frame < clip_frames; ++frame) {
                const auto pose = wand::sample_hp1_skeletal_animation(
                    skin, animation, sequence, duration * static_cast<float>(frame) /
                    static_cast<float>(clip_frames),true,name=="run"||name=="walk");
                if (pose.status != wand::Hp1ProfileStatus::ok) return false;
                float min_y = std::numeric_limits<float>::infinity();
                for (const auto& v : mesh.vertices) {
                    if (v.point_index >= pose.points.size()) return false;
                    min_y = std::min(min_y, pose.points[v.point_index].z *
                        kMetersPerUnrealUnit * actor.draw_scale);
                }
                for (const auto& v : mesh.vertices) {
                    const auto p = pose.points[v.point_index];
                    const float scale = kMetersPerUnrealUnit * actor.draw_scale;
                    const float anchor=(name=="run"||name=="walk")?rest_floor:min_y;
                    std::array<float, 3> model{p.y * scale - mesh_frame.pivot[0] * actor.draw_scale, p.z * scale - anchor,
                        p.x * scale - mesh_frame.pivot[2] * actor.draw_scale};  // Mesh.Origin
                    std::array<float, 3> placed{};
                    if(anchored){placed=anchored_point(p);model={placed[0],draw.base_origin[1]+placed[1]-floor,placed[2]};}
                    height = std::max(height, model[1]);
                    radius = std::max(radius, std::hypot(model[0], model[2]));
                    const auto local = AddVector(draw.base_origin, anchored?placed:RotateYaw(model, draw.base_yaw));
                    vertices->push_back({{local[0], local[1], local[2]},
                        {v.texture_uv[0], v.texture_uv[1]}, {0.0F, 0.0F},
                        mesh.layer_base + v.texture_layer, v.polygon_flags|(apparition?0x20000000U:0U), 0U, packed_light});
                }
            }
            draw.clips.emplace(name, clip);
        }
        if(fluffy_map&&cls=="hub5.fluffy"&&!FluffyBoneSockets(skin,animation,actor.draw_scale,draw))return false;
        if(grounds_cast||chess_cast){  // chess pieces idle on gesture_left
            auto idle_name=chess_cast?std::string("gesture_left"):AsciiFold(idle->name);if(idle_name=="breath")idle_name="breathe";
            if(!draw.clips.contains(idle_name)){HPVR_LOGE("[hpvr.quest.characters] status=IDLE_CLIP_REJECTED actor=%s idle=%s",object.c_str(),idle_name.c_str());return false;}  // diagnosis
            if(!draw.clips.contains("breathe")){
                auto clip=draw.clips.at(idle_name);
                const std::vector<GpuVertex> copy(vertices->begin()+clip.first_vertex,vertices->begin()+clip.first_vertex+draw.vertex_count*clip.frame_count);
                clip.first_vertex=static_cast<std::uint32_t>(vertices->size());vertices->insert(vertices->end(),copy.begin(),copy.end());
                draw.clips.emplace("breathe",clip);
            }
            draw.active_clip=idle_name;
        }
        // A gargoyle's rest pose is its looping 'red' clip.
        if(AsciiFold(actor.qualified_class_name)==gargoyle::kClass&&!draw.clips.contains("breathe")&&draw.clips.contains(std::string(gargoyle::kRedClip))){
            auto clip=draw.clips.at(std::string(gargoyle::kRedClip));
            const std::vector<GpuVertex> copy(vertices->begin()+clip.first_vertex,vertices->begin()+clip.first_vertex+draw.vertex_count*clip.frame_count);
            clip.first_vertex=static_cast<std::uint32_t>(vertices->size());vertices->insert(vertices->end(),copy.begin(),copy.end());
            draw.clips.emplace("breathe",clip);
        }
        // skflyingkeyMesh's only sequence is its LoopAnim 'Fly';
        // it became the idle above, so it is also cooked under its own name.
        if(flying_keys&&cls=="hub5.flyingkey"&&AsciiFold(idle->name)=="fly"&&!draw.clips.contains("fly")&&draw.clips.contains("breathe")){
            auto clip=draw.clips.at("breathe");
            const std::vector<GpuVertex> copy(vertices->begin()+clip.first_vertex,vertices->begin()+clip.first_vertex+draw.vertex_count*clip.frame_count);
            clip.first_vertex=static_cast<std::uint32_t>(vertices->size());vertices->insert(vertices->end(),copy.begin(),copy.end());
            draw.clips.emplace("fly",clip);
        }
        if (!draw.clips.contains("breathe") || (tutorial&&(
            (!classroom && !apparition && !draw.clips.contains("run") && !draw.clips.contains("walk")) ||
            (!classroom && !ghost && !child && !ron_cast && actor.actor_reference!=kHarryActorReference && !draw.clips.contains("talk2")) ||
            (child && !draw.clips.contains("run"))))) {
            HPVR_LOGE("[hpvr.quest.characters] status=CLIPS_REJECTED actor=%s count=%zu",object.c_str(),draw.clips.size());
            return false;
        }
        draw.first_vertex = draw.clips.at("breathe").first_vertex;
        draw.visual_minimum={1e9F,1e9F,1e9F};draw.visual_maximum={-1e9F,-1e9F,-1e9F};
        for(std::size_t i=draw.first_vertex;i<draw.first_vertex+draw.vertex_count;++i)
            for(unsigned axis=0;axis<3;++axis){
                draw.visual_minimum[axis]=std::min(draw.visual_minimum[axis],(*vertices)[i].position[axis]);
                draw.visual_maximum[axis]=std::max(draw.visual_maximum[axis],(*vertices)[i].position[axis]);
            }
        draw.collision_radius = std::clamp(radius * 0.65F, 0.20F, 0.42F);
        draw.collision_min_y = floor;
        draw.collision_max_y = floor + height;
        draw.collision_center = {draw.base_origin[0], floor + height * 0.5F, draw.base_origin[2]};
        targets.push_back({actor.actor_reference,
            {draw.base_origin[0] - radius, floor, draw.base_origin[2] - radius},
            {draw.base_origin[0] + radius, floor + height, draw.base_origin[2] + radius}, !ghost && !child && !draw.player&&
            // Pools and mesh swaps are never spell targets
            !(gameplay_meshes&&gameplay_visuals::IsMeshVariantReference(actor.actor_reference))&&!mesh_variants::IsReference(actor.actor_reference)});
        HPVR_LOGI("[hpvr.quest.characters.cast] actor=%s clips=%zu feet_y=%.3f skin_overrides=%zu debug_crowd=REMOVED",
                  object.c_str(), draw.clips.size(), floor,actor.skins.size());
        draws->push_back(std::move(draw));
    }
    if(layer_budget)HPVR_LOGI("[hpvr.quest.characters.budget] scene_layers=%u budget=%u background_left_out=%zu",
        next_layer,layer_budget,students_left_out);
    *texture_layers = next_layer;
    *character_frame_vertex_count = draws->empty() ? 0U : draws->front().vertex_count;
    *animation_frame_count = kCharacterAnimationFrameCount;
    if(target_descriptors)*target_descriptors=targets;
    return !draws->empty() && spell_targets->SetTargets(targets);
}

std::vector<CollisionTriangle> BuildPropAimTriangles(const std::vector<GpuVertex>& vertices,
    std::uint32_t map_count,const std::vector<KnightDraw>& knights){
    const auto end=knights.empty()?vertices.size():knights.front().first;
    std::vector<GpuVertex> solid(vertices.begin()+map_count,vertices.begin()+end);
    for(auto& v:solid)if(v.polygon_flags&1U)v.polygon_flags|=kPolyNotSolid;
    // Use the visible skeletal rest pose, not the retired static mesh pivot.
    for(const auto& knight:knights)solid.insert(solid.end(),vertices.begin()+knight.first,vertices.begin()+knight.first+knight.count);
    return BuildCollisionTriangles(solid,static_cast<std::uint32_t>(solid.size()));
}
float BasicRayDistance(const std::vector<CollisionTriangle>& triangles,
                       const std::array<float,3>& origin,const std::array<float,3>& direction,
                       std::size_t exclude_first=0,std::size_t exclude_count=0) {
    float nearest=24.0F;
    const auto cross=[](const auto& a,const auto& b)->std::array<float,3>{
        return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
    };
    collision::AlongRay(triangles,origin,direction,nearest,[&](std::size_t index,const CollisionTriangle& t){
        if(index>=exclude_first&&index-exclude_first<exclude_count)return nearest;
        const auto e1=SubtractVector(t.vertices[1],t.vertices[0]);
        const auto e2=SubtractVector(t.vertices[2],t.vertices[0]);
        const auto p=cross(direction,e2);const float det=DotVector(e1,p);
        if(std::abs(det)<1e-7F)return nearest;
        const auto s=SubtractVector(origin,t.vertices[0]);
        const float u=DotVector(s,p)/det;if(u<0||u>1)return nearest;
        const auto q=cross(s,e1);const float v=DotVector(direction,q)/det;
        if(v<0||u+v>1)return nearest;
        const float distance=DotVector(e2,q)/det;
        if(distance>=0.01F)nearest=std::min(nearest,distance);
        return nearest;
    });
    return nearest;
}
bool SpellTargetExposed(const std::vector<CollisionTriangle>& triangles,const std::vector<DoorDraw>& doors,
                        std::int32_t target,const std::array<float,3>& origin,const std::array<float,3>& center){
    const auto delta=SubtractVector(center,origin);const float length=std::sqrt(DotVector(delta,delta));
    if(!std::isfinite(length)||length>24)return false;
    if(length<.01F)return true;
    // Trigger cylinders can protrude through their cover. Test the actual
    // target centre against the current column geometry, not that cylinder.
    for(const auto& door:doors){
        if(!door.grid||door.grid_physics.retired||door.actor_reference==target)continue;
        if(door.collision_first>triangles.size()||door.collision_count>triangles.size()-door.collision_first)return false;
        const auto cover=std::span<const CollisionTriangle>(triangles).subspan(door.collision_first,door.collision_count);
        if(!gnome::CanSee(cover,origin,center))return false;
    }
    return true;
}
bool InClimbLesson(const IntroCutscene& twins,const IntroCutscene& next,const std::array<float,3>& p){
    auto a=twins.trigger_position;const auto& b=next.trigger_position;
    for(const auto& mark:twins.locations)if(AsciiFold(mark.alias)=="hploc2")a=mark.position;
    return p[0]>=std::min(a[0],b[0])-8&&p[0]<=std::max(a[0],b[0])+8&&
           p[2]>=std::min(a[2],b[2])-8&&p[2]<=std::max(a[2],b[2])+8;
}
bool CanCollectBean(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& body,
                    const std::array<float,3>& bean,float reach=.85F,float reach_height=.9F){
    const auto d=SubtractVector(bean,body);if(std::hypot(d[0],d[2])>reach||std::abs(d[1])>reach_height)return false;
    const float length=std::sqrt(DotVector(d,d));
    return length<=0.001F||BasicRayDistance(triangles,body,ScaleVector(d,1.0F/length))>=length-0.03F;
}
std::int32_t CutsceneSpeaker(const IntroCutscene& scene,const CutsceneTrack& track,const std::string& op){
    if(op.size()==5&&op.starts_with("talk"))
        for(const auto& cast:scene.tracks)if(cast.cast_slot==static_cast<unsigned>(op[4]-'0'))return cast.actor_reference;
    return track.actor_reference;
}
std::array<float,3> CrossVector(const std::array<float,3>& left,const std::array<float,3>& right){
    return {left[1]*right[2]-left[2]*right[1],left[2]*right[0]-left[0]*right[2],left[0]*right[1]-left[1]*right[0]};
}
#include "quest_mover_route.inl"  // retail KeyNum, PadLock Event, camera-only scenes
#include "quest_challenge_scene.inl"
#include "quest_spawned_pickup_throw.inl"  // retail SpawnThingy throws
#include "quest_knight_targets.inl"  // knights absorb Flipendo
#include "quest_spell_occlusion.inl"  // knight lock needs a clear world line (VisibleActors)
#include "quest_random_frogs.inl"
#include "quest_resting_rewards.inl"  // released rewards keep their place in the save
// Whether a pickup is drawn now (RecordDraw); the desk bench pickup log uses the same rule.
bool PickupDrawable(const BeanDraw& bean,bool ending_active,const std::vector<ChallengeProp>& props,const ProgressSave& p,
    unsigned map_id,const CardPickupEffect& card_pickup,bool* collecting_out=nullptr){
    if(ending_active)return false;  // the cooked beans are barrage meshes only
    if(bean.source_actor&&!ChallengeRewardsReady(props,bean.source_actor,p))return false;
    if(RandomFrogHides(p,bean))return false;
    if(map_id==0&&bean.kind==1&&p.frog_taken)return false;
    const bool collecting=(bean.kind==2||bean.kind==4)&&card_pickup.active()&&card_pickup.actor==bean.actor_reference;
    if(collecting_out)*collecting_out=collecting;
    if(bean.kind==2&&(!p.card_awarded||(p.card_taken&&!collecting)))return false;
    return collecting||!std::ranges::binary_search(p.collected_beans,bean.actor_reference);
}
#if defined(HPVR_DEVELOPER_MAPS)&&defined(HPVR_PCVR)  // quest_bench_probes.inl
void BenchRememberLevel(const std::vector<GpuVertex>&,const std::vector<BeanDraw>&,const wand::Hp1ActorVisualCensus&,
    const hpvr_hp1_player_start_report&,float);
#endif
#include "quest_broom_scene.inl"
#include "quest_remchase_scene.inl"
#include "quest_flykeys_scene.inl"
#include "quest_charms_scene.inl"
#include "quest_return_scene.inl"
#include "quest_fluffy_scene.inl"
#include "quest_grounds_scene.inl"
#include "quest_creature_scene.inl"
#include "quest_hogfront2_scene.inl"
#include "quest_block_volumes.inl"  // BlockAll/BlockPlayer volumes
#include "quest_mover_encroach.inl"
#include "quest_mover_collision.inl"  // movers posed once, the grid over the level
#include "quest_hogfront3.inl"
#include "quest_fire2_scene.inl"
#include "quest_lev3_intro_scene.inl"
#include "quest_dungeon_scene.inl"  // Lev3_Dungeon adapter
#include "quest_dungeonb_scene.inl"  // Lev3_DungeonB adapter
#include "quest_troll_scene.inl"
#include "quest_world_audio.inl" // generic world audio glue
#include "quest_fire1_scene.inl"  // Lev2_fire1 glue
#include "quest_npc_scene.inl"  // ambient NPCs, teacher poses, mover nav riders
#include "quest_mover_riders.inl"  // cutscene Harry rides movers, mover Base.Velocity
#include "quest_creature_cast.inl"  // CutScene6's doxie runs itself from its Teleport mark
#include "quest_lumos_scene.inl"
#include "quest_predungeon_scene.inl"
#include "quest_gnome_pack_scene.inl"  // Tut1Gnome hide / theft on the other gnome rows
#include "quest_sneak_runtime.inl"
#include "quest_sneak2_scene.inl"  // Lev4_Sneak2 elevators
#include "quest_creatures_runtime.inl"  // CreatureFrame / effect translation
#include "quest_snare_room_runtime.inl"
#include "quest_snare_scene.inl"
#include "quest_vendor_scene.inl"  // retail Teleport
#include "quest_chess_scene.inl"
#include "quest_cutscene_cast.inl"  // CutWalk/Idle/Talk clips and GroundSpeed on every row
#include "quest_final_scene.inl" // Lev5_Final finale glue
#include "quest_ending_scene.inl" // Snapes_Office ending glue
#include "quest_flow_scene.inl"  // placed-Harry spawn, captured walks, retail camera legs, checkpoint gate
#include "quest_effect_mix.inl" // pooled effect mixer glue
#include "quest_character_checkpoint.inl"
#include "quest_broom_avatar.inl"
#include "quest_broom_visuals.inl"
#include "quest_quidditch_scene.inl" // Quidditch (guarded inside)
#include "quest_quidditch_head_clearance.inl"  // quidditch head clearance from the hedge cards (guarded inside)
#include "quest_gameplay_visuals_runtime.inl"  // gameplay object FX

struct FrontDrawRange {std::uint32_t first=0,count=0;};
// Prebuilt Fluffy HUD draws: the EnemyBarEmpty backing and one bar per fill pixel.
std::string FluffyBarKey(unsigned slot,bool asleep,unsigned px){return "fluffy_bar_"+std::to_string(slot)+(asleep?"_1_":"_0_")+std::to_string(px);}
std::string FluffyBarEmptyKey(unsigned slot){return "fluffy_bar_empty_"+std::to_string(slot);}
bool AppendFrontGeometry(QuestFrontEnd& front,std::vector<GpuVertex>& vertices,
                         std::vector<std::uint8_t>& textures,std::uint32_t& layers,
                         std::map<std::string,FrontDrawRange>& ranges,std::uint32_t& count) {
    const auto base=layers;
    for(const auto& t:front.assets.textures){
        if(t.rgba.size()!=256*256*4)return false;
        textures.insert(textures.end(),t.rgba.begin(),t.rgba.end());++layers;
    }
    const auto begin=vertices.size();
    QuestFrontEnd layout;layout.assets=front.assets;
    auto emit_quads=[&](const std::string& key,const std::vector<FrontQuad>& quads){
        if(ranges.contains(key))return;
        FrontDrawRange range{static_cast<std::uint32_t>(vertices.size()),0};
        for(const auto& q:quads){
            const float z=0; // Ordered UI pass, no depth competition between tiles.
            const float x=(q.x-320)*0.004375F,y=(240-q.y)*0.004375F;
            const float w=q.w*0.004375F,h=q.h*0.004375F;
            for(const auto& corner:std::array<std::array<float,2>,6>{{{0,0},{0,1},{1,1},{0,0},{1,1},{1,0}}})
                vertices.push_back({{x+corner[0]*w,y-corner[1]*h,z},
                    {q.u+corner[0]*q.uw,q.v+corner[1]*q.vh},{0,0},
                    base+q.texture,0x40000002U,0U,q.tint});
        }
        range.count=static_cast<std::uint32_t>(vertices.size())-range.first;ranges.emplace(key,range);
    };
    auto emit=[&](){emit_quads(layout.DrawKey(),layout.Quads(false));};
    if(!front.assets.owl_letter.empty()){layout.screen=FrontScreen::Letter;layout.selection=0;emit();}
    // The live texts take their texture layer from it.
    emit_quads("glyph_65",{{0,0,9,12.6F,float('A'%16*16+2)/256,float('A'/16*16+2)/256,5.0F/256,7.0F/256,layout.assets.font,0xffffff}});
    for(unsigned status=0;status<8;++status)emit_quads("voice_aim_"+std::to_string(status),layout.VoiceAimQuads(status));
    for(const auto spell:kVoiceSpells)
        emit_quads("voice_say_"+std::string(VoiceKeyword(spell)),layout.VoiceAimQuads(static_cast<unsigned>(VoiceCastStatus::Listening),VoiceSpokenWords(spell)));
    // Chapter pages, the between-level summary and their overlays.
    for(const auto& [key,quads]:levels::LevelScreenBakes(layout))emit_quads(key,quads);
    for(const auto screen:{FrontScreen::LevelSlots,FrontScreen::LevelStart}){
        layout.screen=screen;
        for(unsigned i=0;i<(screen==FrontScreen::LevelSlots?4U:2U);++i){layout.selection=i;emit();}
    }
    layout.screen=FrontScreen::Main;for(unsigned i=0;i<5;++i){layout.selection=i;emit();}
    layout.screen=FrontScreen::Quidditch;
    for(bool unlocked:{false,true}){layout.practice_unlocked=unlocked;for(unsigned i=0;i<3;++i){layout.selection=i;emit();}}
    layout.screen=FrontScreen::Slots;
    for(unsigned mask=0;mask<8;++mask){for(unsigned s=0;s<3;++s)layout.occupied[s]=(mask&(1U<<s))!=0;
        for(unsigned i=0;i<4;++i){layout.selection=i;emit();}}
    layout.screen=FrontScreen::Slot;
    for(unsigned s=0;s<3;++s){layout.slot=s;
        for(bool b:{false,true}){layout.occupied[s]=b;
            for(unsigned i=0;i<3;++i){layout.selection=i;emit();}}}
    layout.screen=FrontScreen::Replace;for(unsigned i=0;i<2;++i){layout.selection=i;emit();}
    layout.screen=FrontScreen::Pause;
    for(auto paused:{FrontScreen::Game,FrontScreen::Story}){layout.paused=paused;
        for(unsigned stage=0;stage<=23;++stage){layout.progress.quest_stage=stage;
            for(unsigned i=0;i<5;++i){layout.selection=i;emit();}}}
    layout.screen=FrontScreen::Cards;
    for(unsigned page=0;page<cards::kFolioPageCount;++page){ // the EndGame folio: BakeEndGamePanels (row 29)
        layout.card_page=page;for(unsigned i=0;i<cards::kFolioPageSize+3;++i){layout.selection=i;emit();}}
    layout.card_page=0;
    layout.screen=FrontScreen::Report;
    for(unsigned i=0;i<5;++i){layout.selection=i;emit();}
    for(unsigned field=0;field<7;++field)for(unsigned place=0;place<7;++place)for(unsigned digit=0;digit<10;++digit)
        emit_quads("report_digit_"+std::to_string(field)+"_"+std::to_string(place)+"_"+std::to_string(digit),
            layout.ReportDigitQuads(digit,field,place));
    for(unsigned house=0;house<4;++house)for(unsigned fill=1;fill<=256;++fill)
        emit_quads("report_sand_"+std::to_string(house)+"_"+std::to_string(fill),layout.ReportSandQuads(fill,house));
    for(const auto& [key,quads]:layout.FolioBakes())emit_quads(key,quads);
    layout.selection=0;
    layout.screen=FrontScreen::Objective;emit();
    for(auto notice:{FrontScreen::Welcome,FrontScreen::ReleaseEnd}){
        layout.screen=notice;for(unsigned i=0;i<2;++i){layout.selection=i;emit();}
    }
    layout.screen=FrontScreen::Story;for(unsigned i=0;i<layout.assets.story.size();++i){layout.page=i;emit();}
    BakeEndGamePanels(front,emit_quads);  // end-game folio and credits
    layout.screen=FrontScreen::Stub;layout.selection=0;
    for(const auto& message:{"NOT AVAILABLE IN THIS BUILD",kCloseAppHelp,
                            "SAVE FAILED - PREVIOUS SAVE KEPT"}){
        layout.message=message;emit();}
    for(unsigned health=0;health<=100;++health){
        layout.progress.health=health;emit_quads("health_"+std::to_string(health),layout.HudQuads(0,false));
        auto hurt=layout.HudQuads(0,false);for(auto& q:hurt)q.tint=0x4040ff;
        emit_quads("hurt_"+std::to_string(health),hurt);
    }
    layout.progress.health=100;
    if(front.assets.has_boss_art)for(unsigned hits=0;hits<=4;++hits)
        emit_quads("peeves_health_"+std::to_string(hits),layout.PeevesHealthQuads(hits,true));
    if(front.assets.has_boss_art)for(unsigned hits=0;hits<=3;++hits)
        emit_quads("malfoy_health_"+std::to_string(hits),layout.MalfoyHealthQuads(hits,true));
    for(const auto& [key,quads]:layout.LevelHudBakes())emit_quads(key,quads);  // hoop, timer, catch, boss and seed HUD
    // HPHud.DrawEnemyHealth for BroomDraco is continuous:
    // width (USize-97)*GetHealth()+97, baked per bar pixel.
    if(front.assets.has_boss_art&&IsRemembrallChase(front.assets.map_id))for(unsigned px=0;px<=remchase::kDracoBarPixels;++px){
        auto quads=layout.MalfoyHealthQuads(3,true);
        if(quads.size()==2){quads[1].w=97.F+float(px);quads[1].uw=quads[1].w/256.F;}
        emit_quads("draco_chase_health_"+std::to_string(px),quads);
    }
    for(const auto& [key,text]:front.assets.gameplay_popups)emit_quads("popup_"+key,layout.PopupQuads(text));
    if(front.assets.has_fluffy_art)for(unsigned slot=0;slot<fluffy::kHeads;++slot){ // DrawFluffyEnemyHealth, per bar pixel
        emit_quads(FluffyBarEmptyKey(slot),layout.FluffyBarEmptyQuads(slot));
        for(bool asleep:{false,true})for(unsigned px=0;px<=FluffyBarPixelSpan(front.assets.fluffy_bar_size);++px)
            emit_quads(FluffyBarKey(slot,asleep,px),layout.FluffyBarQuads(slot,px,asleep));
    }
    if(front.assets.map_id==1||front.assets.map_id==3)for(unsigned stars=0;stars<=(front.assets.map_id==3?6U:8U);++stars){
        emit_quads("stars_"+std::to_string(stars),layout.ChallengeStarQuads(stars));
        emit_quads("report_stars_"+std::to_string(stars),layout.ChallengeStarQuads(stars,true));
    }
    for(unsigned passes=0;passes<=4;++passes)for(bool ready:{false,true})
        emit_quads("lesson_"+std::to_string(passes)+(ready?"_ready":"_wait"),layout.LessonQuads(passes,ready));
    for(unsigned n=0;n<=512;++n){
        auto quads=layout.HudQuads(n,true);quads.erase(quads.begin(),quads.begin()+2);
        emit_quads("hud_"+std::to_string(n),quads);
    }
    emit_quads("house_points_badge",layout.HousePointQuads());
    for(unsigned n=0;n<100;++n)emit_quads("star_pickup_"+std::to_string(n),layout.StarPickupQuads(n));
    for(unsigned digits=1;digits<=7;++digits)for(unsigned place=0;place<digits;++place)for(unsigned digit=0;digit<10;++digit)
        emit_quads("house_points_"+std::to_string(digits)+"_"+std::to_string(place)+"_"+std::to_string(digit),layout.HousePointQuads(static_cast<int>(digit),place,digits));
    count=static_cast<std::uint32_t>(vertices.size()-begin);
    return !ranges.empty();
}

void EmitChildEvent(ChildSystem& children, std::vector<DoorDraw>& doors,
                    const std::vector<CollisionTriangle>& triangles, const std::string& raw_tag) {
    const auto tag=AsciiFold(raw_tag);
    if (const auto dispatcher=children.dispatchers.find(tag); dispatcher!=children.dispatchers.end()) {
        if (children.pending.size()+dispatcher->second.size()>128) return;
        for (const auto& event:dispatcher->second)
            children.pending.push_back({children.time+event.time,event.tag});
        HPVR_LOGI("[hpvr.quest.dispatcher] status=SCHEDULED tag=%s events=%zu",tag.c_str(),dispatcher->second.size());
    }
    for (auto& door:doors) if(door.tag==tag) {
        door.opening=!door.opening;
        HPVR_LOGI("[hpvr.quest.doors] status=AUTHORED_TOGGLE time=%.3f open=%d",children.time,door.opening);
    }
    for(std::size_t i=0;i<children.spawners.size();++i) {
        auto& spawner=children.spawners[i];
        if(spawner.tag!=tag || children.actors.size()>=64) continue;
        const auto& choice=spawner.choices[spawner.next_choice++%spawner.choices.size()];
        ChildInstance actor;
        actor.model_reference=choice.model_reference;
        actor.spawner=i;
        actor.speed=choice.speed;
        actor.position=spawner.path.front().position;
        float floor;
        if(!FindPropGroundBelow(triangles,actor.position,&floor)) {
            ++children.ground_misses;
            HPVR_LOGE("[hpvr.quest.children.spawn] status=NO_GROUND tag=%s",tag.c_str());
            continue;
        }
        actor.position[1]=floor;
        actor.pause=spawner.path.front().pause;
        const auto delta=SubtractVector(spawner.path[1].position,actor.position);
        actor.yaw=std::atan2(delta[0],delta[2]);
        children.actors.push_back(actor);
        ++children.spawned;
        HPVR_LOGI("[hpvr.quest.children.spawn] status=ACTIVE tag=%s model=%d speed=%.3f time=%.3f",
            tag.c_str(),actor.model_reference,actor.speed,children.time);
    }
}
void AdvanceChildren(ChildSystem& children, std::vector<DoorDraw>& doors,
                     const std::vector<CollisionTriangle>& triangles, float step) {
    if(!std::isfinite(step) || step<=0) return;
    children.time+=step;
    // Copy due events before delivery; a dispatcher may enqueue more events.
    std::vector<TimedSceneEvent> due;
    for(auto it=children.pending.begin();it!=children.pending.end();) {
        if(it->time<=children.time) { due.push_back(*it); it=children.pending.erase(it); }
        else ++it;
    }
    std::stable_sort(due.begin(),due.end(),[](const auto& a,const auto& b){return a.time<b.time;});
    for(const auto& event:due) EmitChildEvent(children,doors,triangles,event.tag);
    for(auto& actor:children.actors) {
        if(!actor.active) continue;
        actor.age+=step;
        if(actor.pause>0) {actor.pause=std::max(0.0F,actor.pause-step);continue;}
        const auto& path=children.spawners[actor.spawner].path;
        if(actor.waypoint>=path.size()) {actor.active=false;++children.destroyed;continue;}
        const auto& point=path[actor.waypoint];
        const auto delta=SubtractVector(point.position,actor.position);
        const float distance=std::hypot(delta[0],delta[2]);
        const float amount=std::min(distance,actor.speed*step);
        auto proposed=actor.position;
        if(distance>0.0001F) {
            proposed[0]+=delta[0]*amount/distance;
            proposed[2]+=delta[2]*amount/distance;
            const auto angle=std::remainder(std::atan2(delta[0],delta[2])-actor.yaw,kTau);
            actor.yaw+=std::clamp(angle,-step*10,step*10);
        }
        // Follow the last supported floor with a small step-up allowance;
        // the next patrol point may be a whole storey above us.
        proposed[1]=actor.position[1]+0.05F;
        float floor=actor.position[1];
        if(FindPropGroundBelow(triangles,proposed,&floor)) {
            proposed[1]=floor; actor.position=proposed;
        } else {
            ++children.ground_misses;
            actor.active=false; ++children.destroyed;
            HPVR_LOGE("[hpvr.quest.children.move] status=NO_GROUND spawner=%zu waypoint=%zu",
                actor.spawner,actor.waypoint);
            continue;
        }
        if(distance<=amount+0.001F) {
            actor.pause=point.pause;
            ++actor.waypoint;
            if(point.destroy || actor.waypoint>=path.size()) {
                actor.active=false;++children.destroyed;
                HPVR_LOGI("[hpvr.quest.children.move] status=DESTROY_AT_PATROL_END spawner=%zu",actor.spawner);
            }
        }
    }
}

#include "quest_passing_students.inl"
#include "quest_broom_environment.inl"
#include "quest_sky_window.inl"
#include "quest_prepared_geometry.inl"
#include "quest_mirror_surfaces.inl"
#include "quest_mirror_cull.inl"
#include "quest_prepared_codec.inl"
#include "quest_gnome_restore.inl"
#include "quest_gnome_movement.inl"
#include "quest_grid_visual_restore.inl"
#include "quest_candle_restore.inl"
#include "quest_candle_sprites.inl"
#include "quest_prop_orientation_restore.inl"
#include "quest_ambient_restore.inl"
#include "quest_actor_light.inl"  // bSpecialLit, AmbientGlow, ScaleGlow
#include "quest_world_fx.inl"
#include "quest_torch_wind.inl"
#include "quest_knight_heads.inl"  // Knight idle on the campaign rows
#include "quest_pawn_fx_scene.inl"  // pawn trails and halos
#include "quest_lock_particles.inl"
#include "quest_mesh_sources.inl"  // indexed meshes for all baked frames

#ifndef HPVR_QUEST_CPU_ONLY
bool BuildRibbonModel(const std::array<float, 3>& start,
                      const std::array<float, 3>& end,
                      const std::array<float, 3>& plane_normal,
                      const float width,
                      const float normal_offset,
                      Matrix4* const output) {
    if (output == nullptr || !std::isfinite(width) || width <= 0.0F)
        return false;
    const std::array<float, 3> delta{
        end[0] - start[0], end[1] - start[1], end[2] - start[2]};
    std::array<float, 3> tangent{};
    std::array<float, 3> normal{};
    if (!NormalizeVector(delta, &tangent) ||
        !NormalizeVector(plane_normal, &normal)) return false;
    std::array<float, 3> side{};
    if (!NormalizeVector(CrossVector(normal, tangent), &side)) return false;
    *output = {
        delta[0], delta[1], delta[2], 0.0F,
        side[0] * width, side[1] * width, side[2] * width, 0.0F,
        normal[0] * 0.001F, normal[1] * 0.001F,
        normal[2] * 0.001F, 0.0F,
        start[0] + normal[0] * normal_offset,
        start[1] + normal[1] * normal_offset,
        start[2] + normal[2] * normal_offset, 1.0F};
    return true;
}

bool CheckVk(const VkResult result, const char* operation) {
    if (result == VK_SUCCESS) {
        return true;
    }
    HPVR_LOGE("[hpvr.quest.scene.vk.error] operation=%s result=%d", operation,
              static_cast<int>(result));
    return false;
}

bool FindMemoryType(const VkPhysicalDevice physical_device,
                    const std::uint32_t type_bits,
                    const VkMemoryPropertyFlags required,
                    std::uint32_t* output_index) {
    VkPhysicalDeviceMemoryProperties properties{};
    vkGetPhysicalDeviceMemoryProperties(physical_device, &properties);
    for (std::uint32_t index = 0; index < properties.memoryTypeCount; ++index) {
        if ((type_bits & (1U << index)) != 0 &&
            (properties.memoryTypes[index].propertyFlags & required) ==
                required) {
            *output_index = index;
            return true;
        }
    }
    return false;
}

bool CreateBuffer(const VkPhysicalDevice physical_device,
                  const VkDevice device,
                  const VkDeviceSize size,
                  const VkBufferUsageFlags usage,
                  const VkMemoryPropertyFlags memory_properties,
                  VkBuffer* output_buffer,
                  VkDeviceMemory* output_memory) {
    VkBufferCreateInfo buffer_info{};
    buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    buffer_info.size = size;
    buffer_info.usage = usage;
    buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (!CheckVk(vkCreateBuffer(device, &buffer_info, nullptr, output_buffer),
                 "vkCreateBuffer")) {
        return false;
    }
    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(device, *output_buffer, &requirements);
    std::uint32_t memory_type = 0;
    if (!FindMemoryType(physical_device, requirements.memoryTypeBits,
                        memory_properties, &memory_type)) {
        HPVR_LOGE("[hpvr.quest.scene.vk] status=BUFFER_MEMORY_TYPE_MISSING");
        vkDestroyBuffer(device, *output_buffer, nullptr);
        *output_buffer = VK_NULL_HANDLE;
        return false;
    }
    VkMemoryAllocateInfo allocate_info{};
    allocate_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocate_info.allocationSize = requirements.size;
    allocate_info.memoryTypeIndex = memory_type;
    if (!CheckVk(vkAllocateMemory(device, &allocate_info, nullptr,
                                  output_memory),
                 "vkAllocateMemory(buffer)")) {
        vkDestroyBuffer(device, *output_buffer, nullptr);
        *output_buffer = VK_NULL_HANDLE;
        return false;
    }
    if (!CheckVk(vkBindBufferMemory(device, *output_buffer, *output_memory, 0),
                 "vkBindBufferMemory")) {
        vkFreeMemory(device, *output_memory, nullptr);
        vkDestroyBuffer(device, *output_buffer, nullptr);
        *output_memory = VK_NULL_HANDLE;
        *output_buffer = VK_NULL_HANDLE;
        return false;
    }
    return true;
}

bool CreateSampledTexture2D(
    const VkPhysicalDevice physical_device, const VkDevice device,
    const VkQueue queue, const std::uint32_t queue_family,
    const std::vector<std::uint8_t>& rgba8, const std::uint32_t width,
    const std::uint32_t height, VkImage* const output_image,
    VkDeviceMemory* const output_memory, VkImageView* const output_view,
    VkSampler* const output_sampler) {
    if (rgba8.empty() || width == 0 || height == 0 ||
        output_image == nullptr || output_memory == nullptr ||
        output_view == nullptr || output_sampler == nullptr) return false;
    VkBuffer staging = VK_NULL_HANDLE;
    VkDeviceMemory staging_memory = VK_NULL_HANDLE;
    if (!CreateBuffer(physical_device, device, rgba8.size(),
                      VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                          VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      &staging, &staging_memory)) return false;
    void* mapped = nullptr;
    if (!CheckVk(vkMapMemory(device, staging_memory, 0, rgba8.size(), 0,
                             &mapped),
                 "vkMapMemory(lightmap)")) {
        vkDestroyBuffer(device, staging, nullptr);
        vkFreeMemory(device, staging_memory, nullptr);
        return false;
    }
    std::memcpy(mapped, rgba8.data(), rgba8.size());
    vkUnmapMemory(device, staging_memory);

    VkImageCreateInfo image_info{};
    image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image_info.imageType = VK_IMAGE_TYPE_2D;
    image_info.format = VK_FORMAT_R8G8B8A8_SRGB;
    image_info.extent = {width, height, 1};
    image_info.mipLevels = 1;
    image_info.arrayLayers = 1;
    image_info.samples = VK_SAMPLE_COUNT_1_BIT;
    image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
    image_info.usage =
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (!CheckVk(vkCreateImage(device, &image_info, nullptr, output_image),
                 "vkCreateImage(lightmap)")) {
        vkDestroyBuffer(device, staging, nullptr);
        vkFreeMemory(device, staging_memory, nullptr);
        return false;
    }
    VkMemoryRequirements requirements{};
    vkGetImageMemoryRequirements(device, *output_image, &requirements);
    std::uint32_t memory_type = 0;
    if (!FindMemoryType(physical_device, requirements.memoryTypeBits,
                        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &memory_type)) {
        vkDestroyBuffer(device, staging, nullptr);
        vkFreeMemory(device, staging_memory, nullptr);
        return false;
    }
    VkMemoryAllocateInfo allocate{};
    allocate.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocate.allocationSize = requirements.size;
    allocate.memoryTypeIndex = memory_type;
    if (!CheckVk(vkAllocateMemory(device, &allocate, nullptr, output_memory),
                 "vkAllocateMemory(lightmap)") ||
        !CheckVk(vkBindImageMemory(device, *output_image, *output_memory, 0),
                 "vkBindImageMemory(lightmap)")) {
        vkDestroyBuffer(device, staging, nullptr);
        vkFreeMemory(device, staging_memory, nullptr);
        return false;
    }

    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pool_info.queueFamilyIndex = queue_family;
    bool ok = CheckVk(vkCreateCommandPool(device, &pool_info, nullptr, &pool),
                      "vkCreateCommandPool(lightmap)");
    VkCommandBuffer command = VK_NULL_HANDLE;
    if (ok) {
        VkCommandBufferAllocateInfo allocate_command{};
        allocate_command.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocate_command.commandPool = pool;
        allocate_command.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocate_command.commandBufferCount = 1;
        ok = CheckVk(vkAllocateCommandBuffers(device, &allocate_command,
                                               &command),
                     "vkAllocateCommandBuffers(lightmap)");
    }
    if (ok) {
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        ok = CheckVk(vkBeginCommandBuffer(command, &begin),
                     "vkBeginCommandBuffer(lightmap)");
    }
    if (ok) {
        VkImageMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = *output_image;
        barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barrier.subresourceRange.levelCount = 1;
        barrier.subresourceRange.layerCount = 1;
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                             nullptr, 1, &barrier);
        VkBufferImageCopy copy{};
        copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        copy.imageSubresource.layerCount = 1;
        copy.imageExtent = {width, height, 1};
        vkCmdCopyBufferToImage(command, staging, *output_image,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0,
                             nullptr, 0, nullptr, 1, &barrier);
        ok = CheckVk(vkEndCommandBuffer(command),
                     "vkEndCommandBuffer(lightmap)");
    }
    if (ok) {
        VkSubmitInfo submit{};
        submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &command;
        ok = CheckVk(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE),
                     "vkQueueSubmit(lightmap)") &&
             CheckVk(vkQueueWaitIdle(queue), "vkQueueWaitIdle(lightmap)");
    }
    if (pool != VK_NULL_HANDLE) vkDestroyCommandPool(device, pool, nullptr);
    vkDestroyBuffer(device, staging, nullptr);
    vkFreeMemory(device, staging_memory, nullptr);
    if (!ok) return false;

    VkImageViewCreateInfo view_info{};
    view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image = *output_image;
    view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view_info.format = VK_FORMAT_R8G8B8A8_SRGB;
    view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    view_info.subresourceRange.levelCount = 1;
    view_info.subresourceRange.layerCount = 1;
    if (!CheckVk(vkCreateImageView(device, &view_info, nullptr, output_view),
                 "vkCreateImageView(lightmap)")) return false;
    VkSamplerCreateInfo sampler_info{};
    sampler_info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampler_info.magFilter = VK_FILTER_LINEAR;
    sampler_info.minFilter = VK_FILTER_LINEAR;
    sampler_info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_info.maxLod = 0.0F;
    return CheckVk(vkCreateSampler(device, &sampler_info, nullptr,
                                   output_sampler),
                   "vkCreateSampler(lightmap)");
}

VkShaderModule CreateShaderModule(const VkDevice device,
                                  const unsigned char* bytes,
                                  const std::size_t byte_count) {
    if (byte_count == 0 || byte_count % sizeof(std::uint32_t) != 0) {
        return VK_NULL_HANDLE;
    }
    VkShaderModuleCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = byte_count;
    info.pCode = reinterpret_cast<const std::uint32_t*>(bytes);
    VkShaderModule module = VK_NULL_HANDLE;
    if (!CheckVk(vkCreateShaderModule(device, &info, nullptr, &module),
                 "vkCreateShaderModule")) {
        return VK_NULL_HANDLE;
    }
    return module;
}

#include "quest_surface_pass.inl"  // translucent / modulated BSP
#include "quest_mesh_cache_gpu.inl"  // indexed meshes
#include "quest_wood_pass.inl"
#include "quest_vr_panel.inl"
#include "quest_static_world_gpu.inl"  // static world cache
#include "quest_dynamic_light.inl"  // light map tiles that change at run time
#include "quest_particle_render.inl"  // ParticleFX atlas, pipelines, draw

#endif

bool LoadOwnedWand(const std::filesystem::path& data_root,
                   std::vector<WandGpuVertex>* const output) {
    if (output == nullptr) {
        return false;
    }
    const std::string package =
        (data_root / "system" / "HPBase.u").string();
    const auto table = wand::inspect_hp1_package_link_table(package);
    const auto wand_reference = FindUniqueRootExport(table, "WandMesh", "Engine.SkeletalMesh");
    if (wand_reference == 0) {
        HPVR_LOGE("[hpvr.quest.wand.data] status=RESOURCE_REJECTED "
                  "package=%s object=WandMesh class=Engine.SkeletalMesh "
                  "reason=missing_ambiguous_or_invalid_package error=%s",
                  package.c_str(), table.error.c_str());
        return false;
    }
    hpvr_hp1_skeletal_mesh_report query{};
    const std::uint32_t query_status =
        hpvr_hp1_load_skeletal_geometry_utf8(
            package.c_str(), wand_reference, 1.0F, nullptr, 0, &query);
    if (query_status != HPVR_HP1_PROFILE_BUFFER_TOO_SMALL ||
        query.status != query_status ||
        query.abi_version != HPVR_HP1_SKELETAL_MESH_ABI_VERSION ||
        query.required_vertex_count == 0 ||
        query.required_vertex_count % 3 != 0) {
        HPVR_LOGE(
            "[hpvr.quest.wand.data] status=QUERY_REJECTED result=%u "
            "report=%u abi=%u vertices=%u error=%s",
            query_status, query.status, query.abi_version,
            query.required_vertex_count, query.error);
        return false;
    }
    std::vector<hpvr_hp1_skeletal_mesh_vertex> source(
        query.required_vertex_count);
    hpvr_hp1_skeletal_mesh_report loaded{};
    const std::uint32_t load_status =
        hpvr_hp1_load_skeletal_geometry_utf8(
            package.c_str(), wand_reference, 1.0F, source.data(),
            static_cast<std::uint32_t>(source.size()), &loaded);
    if (load_status != HPVR_HP1_PROFILE_OK ||
        loaded.status != load_status ||
        loaded.abi_version != HPVR_HP1_SKELETAL_MESH_ABI_VERSION ||
        loaded.written_vertex_count != source.size() ||
        loaded.required_vertex_count != query.required_vertex_count) {
        HPVR_LOGE(
            "[hpvr.quest.wand.data] status=LOAD_REJECTED result=%u "
            "report=%u abi=%u written=%u required=%u error=%s",
            load_status, loaded.status, loaded.abi_version,
            loaded.written_vertex_count, loaded.required_vertex_count,
            loaded.error);
        return false;
    }

    const std::array<float, 3> minimum{
        loaded.bounds_min_m[0], loaded.bounds_min_m[1],
        loaded.bounds_min_m[2]};
    const std::array<float, 3> maximum{
        loaded.bounds_max_m[0], loaded.bounds_max_m[1],
        loaded.bounds_max_m[2]};
    const std::array<float, 3> extent{
        maximum[0] - minimum[0], maximum[1] - minimum[1],
        maximum[2] - minimum[2]};
    std::size_t long_axis = 0;
    if (extent[1] >= extent[0] && extent[1] >= extent[2]) {
        long_axis = 1;
    } else if (extent[2] >= extent[0]) {
        long_axis = 2;
    }
    if (!std::all_of(extent.begin(), extent.end(),
                     [](const float value) {
                         return std::isfinite(value) && value > 0.0F;
                     })) {
        HPVR_LOGE("[hpvr.quest.wand.data] status=INVALID_BOUNDS");
        return false;
    }
    const std::array<std::size_t, 2> cross_axes =
        long_axis == 0 ? std::array<std::size_t, 2>{1, 2}
                       : long_axis == 1
                             ? std::array<std::size_t, 2>{0, 2}
                             : std::array<std::size_t, 2>{0, 1};
    const std::array<float, 3> center{
        (minimum[0] + maximum[0]) * 0.5F,
        (minimum[1] + maximum[1]) * 0.5F,
        (minimum[2] + maximum[2]) * 0.5F};
    const float end_band = extent[long_axis] * 0.18F;
    const auto radial_at = [&](const bool maximum_end) {
        float sum = 0.0F;
        std::uint32_t count = 0;
        for (const auto& vertex : source) {
            const bool at_end =
                maximum_end
                    ? vertex.position_m[long_axis] >=
                          maximum[long_axis] - end_band
                    : vertex.position_m[long_axis] <=
                          minimum[long_axis] + end_band;
            if (at_end) {
                const float u =
                    vertex.position_m[cross_axes[0]] - center[cross_axes[0]];
                const float v =
                    vertex.position_m[cross_axes[1]] - center[cross_axes[1]];
                sum += u * u + v * v;
                ++count;
            }
        }
        return sum / static_cast<float>(std::max(1U, count));
    };
    const bool handle_is_max = radial_at(true) > radial_at(false);
    const float scale = kWandLengthMeters / extent[long_axis];
    output->clear();
    output->reserve(source.size());
    for (const auto& vertex : source) {
        const float t =
            std::clamp(handle_is_max
                           ? (maximum[long_axis] -
                              vertex.position_m[long_axis]) /
                                 extent[long_axis]
                           : (vertex.position_m[long_axis] -
                              minimum[long_axis]) /
                                 extent[long_axis],
                       0.0F, 1.0F);
        output->push_back({
            {(vertex.position_m[cross_axes[0]] - center[cross_axes[0]]) *
                 scale,
             (vertex.position_m[cross_axes[1]] - center[cross_axes[1]]) *
                 scale,
             -t * kWandLengthMeters},
            {0.22F + 0.22F * t, 0.055F + 0.075F * t, 0.015F, 1.0F},
        });
    }
    HPVR_LOGI(
        "[hpvr.quest.wand.data] status=READY mesh=HPBase.WandMesh "
        "mesh_ref=%d vertices=%zu triangles=%zu length_m=%.3f "
        "long_axis=%zu handle_end=%s material=PROCEDURAL_BROWN",
        wand_reference, output->size(), output->size() / 3,
        kWandLengthMeters, long_axis, handle_is_max ? "max" : "min");
    return true;
}

// PlayerStart pitch and roll never reach the spawned pawn: retail keeps the
// yaw only. Lev2_Inc_A carries a stray 416-unit roll; real tilts stay rejected.
bool UprightPlayerStart(const hpvr_hp1_player_start_report& start){
    const auto level=[](std::int64_t units){const auto wrapped=((units%65536)+65536)%65536;return wrapped<=1024||wrapped>=65536-1024;};
    return level(start.rotation_units[0])&&level(start.rotation_units[2]);
}
// IsLoaded for the flag-driven walking rows past Hogwarts Grounds (map 6 Inc_A, map 7 Inc_B,
// ...); the Lev_Tut1 layout checks below would reject them (CPU_LAYOUT_REJECTED).
constexpr bool GenericWalkingRowMap(unsigned map_id){return map_id>kHogwartsGroundsMapId&&IsWalkingSpellMap(map_id);}
constexpr bool GenericWalkingRowLoaded(unsigned map_id,bool graph_healthy,std::size_t scenes,std::size_t creature_plants){
    const auto* row=FindQuestMap(map_id);
    if(!GenericWalkingRowMap(map_id)||!row||!graph_healthy)return false;
    if(row->counts.challenge_scenes&&scenes!=row->counts.challenge_scenes)return false;
    return !HasCreatureRuntime(map_id)||!row->counts.grounds_plants||creature_plants==row->counts.grounds_plants;
}
#ifndef HPVR_QUEST_CPU_ONLY

}  // namespace

// quest_cutscene_presentation.inl
struct CutsceneViewRuntime {
    cutscene_view::Director director;
    std::string scene,target;
    std::array<float,3> pawn{},camera{},focus{},held_position{};bool focus_valid=false;
    bool pawn_valid=false,camera_valid=false,held=false,double_on_stage=false;
    float idle=0;  // seconds since a scene last held the player
    float cover=0;  // black between a scene and the view that follows it (Lev5_FlyKeys take-off)
    std::int32_t subject_actor=0;float subject_age=0;  // who spoke last, and how long ago
    std::array<std::int32_t,4> inside{};  // cast whose body holds the first-person eye now: not drawn
};
// A cast member's last walk after the next scene took over (Lev_Tut1b Nick:
// Release, Sleep 20, MoveTo NickEnd).
struct SceneTail {
    std::int32_t actor=0;
    float delay=0,speed=0;
    std::array<float,3> target{};
};
struct QuestScene::State {
    unsigned map_id=0;
    SceneTail scene_tail;
    std::int32_t harry_actor=kHarryActorReference;
    HogFront3Spawn placed_spawn; // row 10: new game / arrival at harry0
    ChallengeRuntime challenge;
    WorldAudioRuntime world_audio;
    // Lev_Tut1 only: the authored audio events, driven beside its scripted story.
    MapEventGraph audio_graph,initial_audio_graph;
    std::vector<ScriptTrigger> audio_zones;
    bool hall_doors_open=false;
    std::array<float,3> audio_listener{}; // this frame's listener (Lev3_Quid2: the cutscene camera)
    CharmsRuntime charms;
    ReturnRuntime hogwarts_return;
    GroundsRuntime grounds,initial_grounds;
    std::map<std::int32_t,std::vector<emotes::Emote>> cutscene_emotes;  // Emotes[] of the cutscene cast
    MeshVariantRuntime mesh_variants;        // kMapActorMeshSwaps rows
    cutscene_fade::Fade cutscene_fade;        // FadeIn/FadeOut on every row, one owner
    CutsceneViewRuntime cutscene_view;        // pawn eye or authored camera, per shot
    std::vector<PropBlocker> prop_blockers;   // HF2 bBlockPlayers props (player only)
    std::vector<PropCollisionRun> breakable_collision;  // Lev3_Troll sinks
    std::vector<block_volumes::Volume> block_volumes; bool block_volumes_resolving=false;
    std::array<float,3> wall_guard_centre{}; bool wall_guard_valid=false;  // last centre the wall guard passed
    std::vector<std::int32_t> crush_movers;  // ME_CrushWhenEncroach
    MountWalls mount_walls;  // PolyFlags 0x1000 surfaces, the only climbable ones
    CreatureRuntime creatures; // creature director runtime
    Fire1SceneRuntime fire1,initial_fire1;  // Lev2_fire1 seeds, boulders, crabs, pain zones
    Lev3IntroRuntime lev3_intro;
    PreDungeonRuntime predungeon;ReturnMetadata predungeon_sale;
    GnomePack gnome_pack;loose_beans::Field loose_beans;
    DungeonScene dungeon;  // Lev3_Dungeon layer; dungeon.initial is the fresh-map runtime.
    std::optional<std::array<float,3>> dungeon_relocation;  // bridge landing, applied after the scene
    dungeonb::Director dungeonb,initial_dungeonb;DungeonBFrame dungeonb_frame;  // Baron maps only
    FinaleScene finale,initial_finale;
    EndingScene ending; // Snapes_Office (HasEndingScene)
    flow::FrontendFlow story_flow;  // map interlude (InterludeStoryBook)
    unsigned creatures_pending_damage=0; // SpecialEvent damage and spell-hit spike volleys, applied next tick.
    Fire2Runtime fire2,initial_fire2;  // Lev2_Fire2 creatures
    NpcRuntime npcs;  // ambient animals, idle baseChars, lesson teachers, mover nav riders
    LumosScene lumos,initial_lumos;
    ReturnRuntime lumos_peeves;bool lumos_peeves_loaded=false;  // Lev3_Lumos arena tut3Peeves (HasLumosChallengeRules)
    PreDungeonRuntime lumos_patrol;  // Lev3_Lumos bFollowPatrolPoints walkers (gen_male_0)
    TrollChapterRuntime troll;  // Lev3_PreTroll / Lev3_Troll
    SneakRuntime sneak,initial_sneak;bool sneak_frozen=false;float sneak_hand_alpha=1;
    sneak::Surface sneak_surface=sneak::Surface::Unknown;  // logged on change
    float sneak_opacity=1;  // InvisibleHarry Opacity: the cloaked pawn draws translucent in theatrical cutscenes
    ElevatorRuntime elevators;Hub4PeevesRuntime hub4_peeves;  // ElevatorMover keys; hub4Peeves flyby
    SnareSceneRuntime snare,initial_snare; // Lev5_Snare room director (HasSnareRoom)
    ChessRuntime chess;
    ReturnAppleVisual return_apple;
    ReturnAppleVisual return_scroll;
    ReturnCrackerVisual return_cracker;
    ReturnMalfoyRuntime return_duel;
    FluffySceneRuntime fluffy,initial_fluffy;FluffyFluteInput fluffy_input;FluffyControlState fluffy_control;
    BroomRuntime broom;
    RemChaseRuntime remchase;
    GameplayVisualsRuntime gameplay_visuals;
    PawnShadows pawn_shadows;KnightHeads knight_heads;FxProps fx_props;FluffyPoser fluffy_poser;bool fluffy_lulled=false;  // runtime meshes, Fluffy's head channels
#if HPVR_ENABLE_QUIDDITCH_RUNTIME
    QuidditchRuntime quidditch;
#endif
    FlyKeysRuntime flykeys;
    BroomVisuals broom_visuals;
    BroomAvatar broom_avatar;
    VkBuffer broom_avatar_buffer=VK_NULL_HANDLE;
    VkDeviceMemory broom_avatar_memory=VK_NULL_HANDLE;
    // Sky room copies, then hidden PF_FakeBackdrop window copies (see BuildSkyBackdropPrepass).
    VkBuffer sky_backdrop_buffer=VK_NULL_HANDLE;
    VkDeviceMemory sky_backdrop_memory=VK_NULL_HANDLE;
    std::uint32_t sky_prepass_vertices=0,backdrop_prepass_vertices=0;
    SkyWindows sky_windows;
    SurfacePassGpu surface_pass;
    WoodPassGpu wood;
    VrPanelGpu vr_panel;
    bool recenter_wanted=false;  // RECENTER VIEW in the VR menu
    DynamicLightTiles dynamic_light;
    VkBuffer broom_particle_buffer=VK_NULL_HANDLE;
    VkDeviceMemory broom_particle_memory=VK_NULL_HANDLE;
    void* broom_particle_mapped=nullptr;
    bool travel_pending=false,travel_blocked=false;
    bool arrival_save_pending=false; // First-tick autosave after a campaign travel.
    ProgressSave travel_progress;
    ProgressSave travel_origin;
    unsigned travel_slot=0;
    ReflectionHistory reflections;
    PlanarMirrorTarget mirror_target;
    std::vector<MirrorSurface> mirrors;
    std::vector<bool> captured_mirrors;
    MirrorCulling mirror_culling;std::vector<perf::DrawRange> mirror_ranges;
    VkPipeline mirror_capture_blend=VK_NULL_HANDLE;  // translucent faces seen in the mirror
    VkPipeline mirror_capture_pipeline=VK_NULL_HANDLE,mirror_composite_pipeline=VK_NULL_HANDLE,mirror_veil_pipeline=VK_NULL_HANDLE;
    VkPipelineLayout mirror_layout=VK_NULL_HANDLE;
    QuestFrontEnd frontend;
    WelcomeFirstStep first_step;
    CameraReturn exit_return;
    CinematicPanelAnchor front_anchor;
    bool lesson_finish_pending=false;
    std::map<std::string,FrontDrawRange> front_draws;
    std::uint32_t front_vertex_count=0;
    Matrix4 front_transform{};
    Matrix4 hud_transform{};
    Matrix4 effect_view_transform{};
    float bean_hud_time=0;
    float star_hud_time=0;
    float seed_hud_time=0;unsigned seed_hud_count=0;bool catch_prompt_shown=false;  // SeedHudItem.Show
    HousePointHud house_point_hud;
    bool front_anchor_valid=false, restore_pending=false, restoring=false;
    std::array<float,3> platform_transport{};
    std::array<float,3> support_velocity{};  // Velocity of the mover Harry stands on (m/s), AdvanceChallenge
    ProgressSave placement;
    IntroCutscene initial_intro;
    IntroCutscene ron_intro;
    IntroCutscene twins_intro, next_room, jump_finish, ron_lead, twins_transfer, peeves_departure;
    std::vector<PathWalk> path_walks;  // TriggerSetBaseCharOnPatrolPath students
    TouchCylinder twins_plot;bool twins_plot_seen=false;  // CutScene2: `Animate Plot` on the waiting twins
    IntroCutscene card_scene,lesson_exit;
    bool lesson_intro_started=false,tracking_active=true,peeves_hit=false;
    float damage_cooldown=0,lesson_wait=0;
    std::size_t frog_sound=0,card_sound=0,star_sound=0;
    float peeves_time=0;
    std::array<float,3> peeves_from{},peeves_to{};
    std::array<float,3> peeves_trigger{},peeves_home{};
    std::array<float,3> peeves_retreat{};
    tut1_peeves::Route tut1_peeves_route;tut1_peeves::State tut1_peeves;bool tut1_peeves_trail=false;
    haptics::Pulse haptic;  // TakeHaptic
    std::vector<TorchWind> torch_winds;  // maps 17, 18
    struct BumpState { bool near=false; float cooldown=0; std::size_t next=0; bool purchase_armed=false; };
    std::map<std::int32_t,BumpState> bump_states;
    std::int32_t bump_actor=0;
    float bump_cooldown=0,bump_restore_yaw=0;
    std::string bump_loop,bump_stop;  // baseChar.stateEmoting: clips still due after the current one
    std::vector<CollisionTriangle> closed_secret_wall,closed_reward_wall;
    std::vector<PassingZone> passing_zones;  // TriggerSpwnBsChrOnPPnt of an ambient-patrol row
    PatrolFloor patrol_floor;  // floor heights of the ambient patrol
    TutorialDoorRuntime tutorial_doors;  // Lev_Tut1 story doors
    std::vector<std::int32_t> random_containers;  // chests and cauldrons that may give a frog
    RetailSpawnThrows spawn_throws;  // quest_spawned_pickup_throw.inl
    std::vector<CollisionTriangle> prop_aim_triangles;
    bool bean_twins_staged=false;
    RewardApproach reward_approach;
    float health_flash_time=0;
    float death_time=-1,death_duration=0;
    ProgressSave death_checkpoint,challenge_start_checkpoint,challenge_initial_checkpoint;
    bool death_checkpoint_valid=false,challenge_start_checkpoint_valid=false,challenge_initial_checkpoint_valid=false;
    float lesson_ghost_time=0;
    AmbientGhost ambient_ghost;  // Ghost0 outside the lesson
    std::array<float,3> lesson_ghost_center{},lesson_ghost_direction{};
    std::array<IntroCutscene,4> story_encounters;
    std::vector<KnightDraw> knights;
    std::vector<BeanDraw> beans;
    float rim_wait=0,rim_push=0;  // see kRimRetrySeconds, kRimPushSeconds
    ClimbMotion climb;
    JumpMotion jump;
    bool jump_down=true,jump_pending=false;
    float physics_step=0;
    float bean_time=0;
    CardPickupEffect card_pickup;
    std::vector<PickupFlight> pickup_flights;
    std::array<float,3> last_player{};
    std::array<float,3> player_capsule{};
    bool player_capsule_valid=false;
    std::vector<RetailAimCylinder> retail_aim_cylinders;  // tentacula heads: retail TraceActors cylinders (aim blockers)
    float last_yaw=0, save_clock=0;
    ChildSystem children;
    std::vector<DoorDraw> doors;
    std::vector<SceneLight> dark_lights;
    AbyssFogVolume abyss_fog;
    Matrix4 abyss_scene_to_source{};
    VkBuffer abyss_uniform_buffer = VK_NULL_HANDLE;
    VkDeviceMemory abyss_uniform_memory = VK_NULL_HANDLE;
    void* abyss_uniform_mapped = nullptr;
    std::uint32_t abyss_uniform_stride = 0, abyss_frame_slots = 0, abyss_disabled_offset = 0;
    std::vector<GpuVertex> vertices;
    std::uint32_t map_vertex_count = 0;
    std::uint32_t fixture_vertex_count = 0;
    std::size_t fixture_actor_count = 0;
    std::uint32_t character_frame_vertex_count = 0;
    std::uint32_t animation_frame_count = 0;
    std::uint32_t current_animation_frame = 0;
    float animation_elapsed_seconds = 0.0F;
    WorldEffectsClock effects_clock;
    std::vector<std::uint8_t> texture_rgba8;
    std::uint32_t texture_width = 0;
    std::uint32_t texture_height = 0;
    std::uint32_t texture_layers = 0;
    std::uint32_t fire_texture_layer =
        std::numeric_limits<std::uint32_t>::max();
    std::vector<std::uint8_t> lightmap_rgba8;
    std::uint32_t lightmap_width = 0;
    std::uint32_t lightmap_height = 0;
    std::size_t decoded_lightmaps = 0;
    std::size_t decoded_textures = 0;
    std::size_t fallback_materials = 0;
    float player_start_yaw = 0.0F;
    std::vector<WandGpuVertex> wand_vertices;
    std::vector<WandGpuVertex> glow_vertices;
    std::vector<CharacterDraw> character_draws;
    QuestSpellTargets spell_targets;
    SpellProjectile projectile;
    BasicCast basic_cast;
    std::int32_t aim_actor=0,wand_lock_actor=0;
    std::array<float,3> aim_minimum{},aim_maximum{};
    bool wand_lock_valid=false;
    bool wand_was_held=false,wand_cast_consumed=false;
    CastingMode wand_cast_mode=CastingMode::Classic;
    std::array<float,3> wand_lock_point{};
    std::array<float,3> wand_lock_actor_offset{};
    std::uint64_t automatic_cast_serial=0;
    TargetMarkerBatch target_marker;
    std::array<TargetMarkerBatch,4> charms_markers;  // Alohomora, Wingardium, Incendio, Lumos
    std::uint32_t target_marker_texture_layer=0;
    std::uint32_t smoke_texture_layer=0;
    unsigned voice_status=0;
    bool wand_voice_mode=false;
    bool voice_cast_this_hold=false;
    VoiceRepeatCooldown voice_repeat;
    std::vector<CollisionTriangle> collision_triangles;
    collision::CollisionGrid<CollisionTriangle> collision_grid;  // over collision_triangles, see UseCollisionGrid
    MoverCollision mover_collision;
    std::vector<ScriptTrigger> script_triggers;
    std::vector<FlameEmitter> flames;
    std::vector<GlowEmitter> glows;
    std::vector<AmbientParticleEmitter> ambient_emitters;
    std::vector<AmbientParticleEmitter> lock_emitters;
    // Draw culling: per-draw bounding spheres in vertex space on every map, world runs of the old
    // path on the preview rows (UsesPreviewDrawCulling). Built at load, never cooked.
    struct PreviewCulling {
        bool enabled=false;
        bool preview_row=false;  // the old path culls its world runs, skips sub-pixel clusters and batches torches
        std::vector<perf::WorldChunk> world;     // index-buffer ranges of world_indices
        std::vector<std::uint32_t> world_indices; // world triangles by 8 m cell (mirrors left out)
        VkBuffer index_buffer=VK_NULL_HANDLE;VkDeviceMemory index_memory=VK_NULL_HANDLE;
        std::vector<perf::Sphere> characters,doors,props,beans;
        std::unordered_map<std::uint32_t,perf::Sphere> clips;  // by first vertex: actors swap their clips (quest_mesh_variants_runtime.inl)
        std::vector<perf::Vec3> flame_positions;std::vector<float> flame_scales;
    } culling;
    StaticWorldGpu static_world;
    void DrawWorldClass(VkCommandBuffer command,const perf::Frustum& frustum,static_world::Class surface)const;
    void DrawStaticWorld(VkCommandBuffer command,const perf::Frustum& frustum,bool separate_wood)const;
    void DrawWorldWood(VkCommandBuffer command,const perf::Frustum& frustum)const;
    world_fx::World world_fx;  // ParticleFX/TriggerLight/ViewFlash/zone pan
    mutable std::vector<ParticleGpuVertex> particle_repeat;  // where the second eye builds the particles the first eye uploaded
    mutable ParticleFxGpu particle_fx_gpu;  // written by the const RecordSpellDraw
    std::uint32_t lock_texture_layer=0;
    std::uint32_t feather_texture_layer=0;
    unsigned snail_texture_layer=0;
    std::size_t script_actor_count = 0;
    std::size_t script_event_edge_count = 0;
    std::size_t authored_light_count = 0;
    IntroCutscene intro_cutscene;
    QuestAudio audio;
    std::array<float,3> ambient_position{};
    float ambient_radius=0,ambient_volume=0;
    std::vector<AmbientLoopEmitter> ambient_loop_emitters;

    VkPhysicalDevice physical_device = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    std::uint32_t queue_family = 0;
    VkBuffer vertex_buffer = VK_NULL_HANDLE;
    VkDeviceMemory vertex_memory = VK_NULL_HANDLE;
    VkBuffer spell_particle_buffer=VK_NULL_HANDLE;
    VkDeviceMemory spell_particle_memory=VK_NULL_HANDLE;
    void* spell_particle_mapped=nullptr;
    VkBuffer candle_particle_buffer=VK_NULL_HANDLE;
    VkDeviceMemory candle_particle_memory=VK_NULL_HANDLE;
    void* candle_particle_mapped=nullptr;
    std::uint32_t candle_particle_capacity=0;
    VkBuffer notice_buffer=VK_NULL_HANDLE;
    VkDeviceMemory notice_memory=VK_NULL_HANDLE;
    void* notice_mapped=nullptr;
    unsigned notice_count=0;
    std::string notice_text;
    bool notice_dirty=true;
    // subtitle / prompt overlay (quest_subtitle_runtime.inl).
    subtitles::Strings subtitle_strings;
    subtitles::Presenter subtitle_panel;
    VkBuffer subtitle_buffer=VK_NULL_HANDLE;
    VkDeviceMemory subtitle_memory=VK_NULL_HANDLE;
    void* subtitle_mapped=nullptr;
    unsigned subtitle_count=0;
    std::uint64_t subtitle_generation=~0ULL,subtitle_shown=0,subtitle_starts=0;
    Matrix4 subtitle_world_transform{};
    VkImage texture_image = VK_NULL_HANDLE;
    VkDeviceMemory texture_memory = VK_NULL_HANDLE;
    VkImageView texture_view = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;
    VkImage lightmap_image = VK_NULL_HANDLE;
    VkDeviceMemory lightmap_memory = VK_NULL_HANDLE;
    VkImageView lightmap_view = VK_NULL_HANDLE;
    VkSampler lightmap_sampler = VK_NULL_HANDLE;
    VkDescriptorSetLayout descriptor_set_layout = VK_NULL_HANDLE;
    VkDescriptorPool descriptor_pool = VK_NULL_HANDLE;
    VkDescriptorSet descriptor_set = VK_NULL_HANDLE;
    VkPipelineLayout pipeline_layout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkPipeline mover_pipeline = VK_NULL_HANDLE;
    VkPipeline death_pipeline = VK_NULL_HANDLE;
    VkPipeline frontend_pipeline = VK_NULL_HANDLE;
    VkPipeline ghost_pipeline = VK_NULL_HANDLE;
    // Peeves: depth-only pass, then blended colour at equal depth, so his own
    // back faces cannot paint over his face while he fades.
    VkPipeline ghost_prepass_pipeline = VK_NULL_HANDLE;
    VkPipeline ghost_equal_pipeline = VK_NULL_HANDLE;
    VkBuffer wand_vertex_buffer = VK_NULL_HANDLE;
    VkDeviceMemory wand_vertex_memory = VK_NULL_HANDLE;
    VkPipelineLayout wand_pipeline_layout = VK_NULL_HANDLE;
    VkPipeline wand_pipeline = VK_NULL_HANDLE;
    VkPipeline wand_cloak_depth = VK_NULL_HANDLE, wand_cloak_pipeline = VK_NULL_HANDLE;  // InvisibleHarry
    VkPipeline effect_pipeline = VK_NULL_HANDLE;
    VkPipelineLayout particle_pipeline_layout = VK_NULL_HANDLE;
    VkPipeline particle_pipeline = VK_NULL_HANDLE;
    VkBuffer guide_vertex_buffer = VK_NULL_HANDLE;
    VkDeviceMemory guide_vertex_memory = VK_NULL_HANDLE;
    VkBuffer glow_vertex_buffer = VK_NULL_HANDLE;
    VkDeviceMemory glow_vertex_memory = VK_NULL_HANDLE;
    VkBuffer particle_vertex_buffer = VK_NULL_HANDLE;
    VkDeviceMemory particle_vertex_memory = VK_NULL_HANDLE;
    MeshCacheGpu meshes;
    void BuildMeshes();
    bool UploadMeshes();
    // Vertices appended after the character/bean/mirror ranges (front HUD bake, map 4 apple and
    // cracker, chase meshes). Shared by IsLoaded and the desk bench CPU_LAYOUT_REJECTED diagnosis so
    // the two layout checks cannot drift apart again.
    [[nodiscard]] std::uint64_t AuxiliaryVertexCount() const {
        return static_cast<std::uint64_t>(front_vertex_count)+return_apple.count+return_cracker.total+
            remchase.remembrall_mesh.count+remchase.bludger_mesh.count+fx_props.vertex_total+knight_heads.vertex_total;
    }
};

QuestScene::QuestScene() : state_(std::make_unique<State>()) {}

QuestScene::~QuestScene() {
    DestroyGpu();
}

bool QuestScene::LoadFromOwnedData(const std::filesystem::path& data_root,const std::filesystem::path& save_root,unsigned map_id) {
    wand::Hp1PackageReadScope package_reads;
    // Only ANativeActivity private storage. Never derive saves from owned data.
#if defined(_WIN32)
    // PCVR: the host passes its per-user private folder; it must never lie
    // inside the imported game data (hpvr/quest_pcvr_paths.h, host-tested).
    if(!IsPcvrPrivateSaveRoot(data_root,save_root))return false;
#else
    const auto private_save=save_root.lexically_normal().generic_string();
    if(private_save!="/data/user/0/io.github.hpvr.quest/files/SaveGames" &&
       private_save!="/data/data/io.github.hpvr.quest/files/SaveGames"
       )return false;
#endif
    State& state = *state_;
    const auto* descriptor=FindQuestMap(map_id);
    if(!descriptor)return false;
    if (IsLoaded()) {
        return true;
    }
    state.map_id=map_id;state.harry_actor=descriptor->harry_actor;
    SceneLoadTrace load_trace(save_root,map_id);
    // Silent rejections become the reason shown on the main-menu error notice.
    const auto reject=[&](const char* reason){SceneLoadTrace::Note(save_root,map_id,reason);return false;};
    const std::filesystem::path map_package = data_root / descriptor->package_path;
    try {
        hpvr_hp1_player_start_report player_start{};
        const std::string map_utf8 = map_package.string();
        const std::uint32_t player_status = hpvr_hp1_load_player_start_utf8(
            map_utf8.c_str(), kMetersPerUnrealUnit, 0, &player_start);
        if (player_status != HPVR_HP1_PROFILE_OK ||
            player_start.status != HPVR_HP1_PROFILE_OK ||
            player_start.abi_version != HPVR_HP1_PLAYER_START_ABI_VERSION ||
            player_start.location_serialized == 0 ||
            !UprightPlayerStart(player_start)) {
            HPVR_LOGE(
                "[hpvr.quest.scene.data] status=PLAYER_START_REJECTED "
                "result=%u report=%u error=%s",
                player_status, player_start.status, player_start.error);
            SceneLoadTrace::Note(save_root,map_id,std::string("PLAYER START: ")+player_start.error);
            return false;
        }

        const float player_start_yaw =
            static_cast<float>(player_start.rotation_units[1]) * kTau /
            65536.0F;
        WorldMetadata world;
        if (!LoadWorldMetadata(data_root, map_package, player_start,
                               player_start_yaw, &world)) {
            return reject("WORLD METADATA");
        }
        PreparedGeometry geometry;
        bool prepared=false;
        const auto cache_path=data_root/"Cache/Scenes"/("map-"+std::to_string(map_id)+".hpvc");
        std::error_code cache_error;
        if(std::filesystem::is_regular_file(cache_path,cache_error)){
            load_trace.Stage("ASSET_CACHE_VALIDATE_BEGIN");
            try{
                const auto fingerprint=cache::ComputeSourceFingerprint(data_root,map_id);
                cache::Reader reader(cache_path,map_id,fingerprint);
                const auto reserve=prepared_codec::kMaxFrontendVertexReserve+((HasGnomes(map_id)||HasGroundsRuntime(map_id))?kPreparedGnomeVertexReserve:0);
                auto candidate=ReadPreparedGeometry(reader,reserve);
                reader.Finish();
                if(!ValidatePreparedGeometry(candidate))throw std::runtime_error("invalid prepared geometry layout");
                geometry=std::move(candidate);prepared=true;
                HPVR_LOGI("[hpvr.quest.scene.prepared] status=HIT map=%u schema=1 cook=%u vertices=%zu",map_id,cache::CookRevision(map_id),geometry.vertices.size());
                load_trace.Stage("ASSET_CACHE_READY");
            }catch(const std::exception& e){
                HPVR_LOGE("[hpvr.quest.scene.prepared] status=REBUILD map=%u reason=%s",map_id,e.what());
                SceneLoadTrace::Note(save_root,map_id,std::string("SCENE CACHE REJECTED: ")+e.what());
                load_trace.Stage("ASSET_CACHE_REJECTED_REBUILD");
            }
        }
        if(!prepared){
            if(!PrepareGeometryFromOwnedData(data_root,map_id,player_start,player_start_yaw,world,geometry,
                [&](const char* stage){load_trace.Stage(stage);}))return reject("RUNTIME SCENE PREPARATION");
            HPVR_LOGI("[hpvr.quest.scene.prepared] status=RUNTIME_PREPARED map=%u",map_id);
        }
        const auto quest_census=wand::inspect_hp1_actor_visuals(map_package);
        // A campaign row without a Harry export resolves the placed Harry.
        if(!state.harry_actor)state.harry_actor=campaign::CensusHarryActor(quest_census);
        if(!state.harry_actor)return reject("PLACED HARRY");
        GridVisualRestoreStats grid_visuals;
        if(!RestorePreparedGridVisuals(geometry,data_root,map_package,quest_census,&grid_visuals)){
            HPVR_LOGE("[hpvr.quest.grid.visual] status=REJECTED");return reject("GRID MOVER VISUALS");
        }
        HPVR_LOGI("[hpvr.quest.grid.visual] status=READY movers=%u vertices=%u new_layers=%u",
            grid_visuals.movers,grid_visuals.vertices,grid_visuals.texture_layers_added);
        if(HasGnomes(map_id)||HasGroundsRuntime(map_id)){
            if(!prepared)geometry.vertices.reserve(geometry.vertices.size()+prepared_codec::kMaxFrontendVertexReserve+kPreparedGnomeVertexReserve);
            const auto clips=RestorePreparedGnomeClips(geometry,data_root);
            if(!clips.valid){HPVR_LOGE("[hpvr.quest.gnomes.clips] status=REJECTED reason=%s",clips.error);return reject("GNOME ANIMATION CLIPS");}
            HPVR_LOGI("[hpvr.quest.gnomes.clips] status=READY actors=%zu clips=%zu vertices=%zu",clips.actors,clips.clips,clips.vertices);
            const auto dark=wand::repair_hp1_bsp_dark_lightmaps(map_package,kMaximumTriangles,
                geometry.decoded_lightmaps,geometry.lightmap_width,geometry.lightmap_height,geometry.lightmaps);
            if(dark.status!=wand::Hp1ProfileStatus::ok){HPVR_LOGE("[hpvr.quest.darklight] status=REJECTED reason=%s",dark.error.c_str());return reject("DARK LIGHTMAPS");}
            HPVR_LOGI("[hpvr.quest.darklight] status=READY lights=%zu tiles=%zu texels=%zu staged_bytes=%zu",
                dark.dark_light_actor_count,dark.affected_lightmaps,dark.changed_texels,dark.staged_bytes);
        }
        if(!RestorePickupCardIds(quest_census,geometry.beans)){
            HPVR_LOGE("[hpvr.quest.cards] status=REJECTED reason=missing_owned_card_id");return false;
        }
        BindPickupReach(quest_census,geometry.beans);
        const auto prop_restore=RestorePreparedPropOrientations(geometry);
        if(!prop_restore.valid){HPVR_LOGE("[hpvr.quest.props.orientation] status=REJECTED reason=%s",prop_restore.error);return reject("PROP ORIENTATIONS");}
        HPVR_LOGI("[hpvr.quest.props.orientation] status=AUTHORED cauldrons=%zu vertices=%zu",prop_restore.props,prop_restore.vertices);
        const auto candle_restore=RestorePreparedCandleFixtures(geometry);
        HPVR_LOGI("[hpvr.quest.fixtures] restored=%zu removed_flame_faces=%zu wick_anchors=%zu",candle_restore.fixtures,candle_restore.removed_faces,candle_restore.wick_anchors);
        const auto candle_sprites=PlaceCandleSprites(geometry.flames,candle_restore.wicks,quest_census,player_start,player_start_yaw);
        HPVR_LOGI("[hpvr.quest.candles] sprites=%zu replaced=%zu mesh_flames=%zu flames=%zu",candle_sprites.sprites,candle_sprites.replaced,candle_sprites.baked,geometry.flames.size());
        state.ambient_emitters=RestorePreparedAmbientParticles(geometry,quest_census,player_start,player_start_yaw);
        HPVR_LOGI("[hpvr.quest.ambient] blue_emitters=%zu",state.ambient_emitters.size());

        LoadSceneWorldFx(state.world_fx,data_root,quest_census,player_start,player_start_yaw,world_fx::DrawEnabledForMap(map_id));  // cauldron particles on rows 6+
        (void)AppendSceneChessWorldFx(state.world_fx,data_root,quest_census,player_start,player_start_yaw);  // ChessExplo/ChessTrail before the atlas
        state.world_fx.draw_enabled=world_fx::DrawEnabledForMap(map_id);  // every map
        state.world_fx.draw_light_glows=world_fx::LightGlowsForMap(map_id);
        if(IsFlyKeysMap(map_id))(void)AppendFlyKeysTrails(state.world_fx,data_root,quest_census,player_start,player_start_yaw);  // badkeys / Snitch_FX trails
        if(IsRemChaseMap(map_id))RegisterRemChaseFx(state.world_fx,data_root,state.remchase);  // Bludger_Explo, Quaffle_FX
        LoadPawnFx(state.world_fx,data_root,quest_census,player_start,player_start_yaw);  // trails and halos, after the FlyKeys trails
        LoadFxClasses(state.world_fx,data_root,map_id);  // script-spawned bursts
        if(HasFluffyBoss(map_id))RegisterFluteFx(state.world_fx,data_root);
        (void)LoadGameplayVisuals(state.gameplay_visuals,state.world_fx,data_root,quest_census,player_start,player_start_yaw,map_id);  // before the atlas
        if(HasCastleRewards(map_id)){state.mirrors=FindMirrorSurfaces(geometry.vertices,geometry.map_vertices);BindMirrorMovers(state.mirrors,geometry.doors);}
        if(HasErisedMirror(map_id))state.mirrors=FindErisedMirrors(geometry.vertices,geometry.map_vertices,quest_census,player_start,player_start_yaw);
        HPVR_LOGI("[hpvr.quest.mirror] surfaces=%zu",state.mirrors.size());
        state.crush_movers=CrushMovers(quest_census);
        state.mount_walls=BindMountWalls(geometry.vertices,geometry.map_vertices,geometry.doors,map_id);
        auto loaded_vertices=std::move(geometry.vertices);
        if(map_id==3||HasGroundsRuntime(map_id))AppendWaterSurfaceGeometry(state.mirrors,loaded_vertices);
        auto loaded_textures=std::move(geometry.textures);
        auto loaded_collision_triangles=std::move(geometry.collision);
        if(map_id==kHogwartsReturnMapId)OrientReturnStudentDoors(geometry.doors);
        auto loaded_doors=std::move(geometry.doors);
        auto loaded_character_draws=std::move(geometry.characters);
        ApplyActorVulnerability(quest_census,loaded_character_draws);
        if(quidditch::quid2::HasRetailPresentation(map_id))for(const auto& o:quidditch::quid2::CollectActorOpacity(quest_census))
            for(auto& draw:loaded_character_draws)if(draw.actor_reference==o.actor_reference)draw.opacity=o.opacity;
        if(HasQuidditchMatch(map_id)){  // Harry sits on the same broom in the matches
            const auto player=std::ranges::find_if(loaded_character_draws,[](const auto& draw){return draw.player;});
            const bool built=player!=loaded_character_draws.end()&&BuildBroomAvatar(data_root,loaded_vertices,*player,state.broom_avatar);
            HPVR_LOGI("[hpvr.quest.broom.avatar] quidditch=1 built=%d vertices=%u frames=%u",built,state.broom_avatar.vertex_count,state.broom_avatar.frame_count);
        }
        if(map_id==2||IsRemChaseMap(map_id)||IsFlyKeysMap(map_id)){  // mounted avatar
            const auto player=std::ranges::find_if(loaded_character_draws,[](const auto& draw){return draw.player;});
            if(player==loaded_character_draws.end()||!BuildBroomAvatar(data_root,loaded_vertices,*player,state.broom_avatar))return reject("BROOM AVATAR");
            HPVR_LOGI("[hpvr.quest.broom.avatar] body=%d vertices=%u frames=%u hidden_triangles=%u broom_triangles=%u",
                !state.broom_avatar.broom_only,state.broom_avatar.vertex_count,state.broom_avatar.frame_count,
                state.broom_avatar.removed_triangles,state.broom_avatar.broom_triangles);
        }
        if(HasQuidditchMatch(map_id)){  // the match robe body; a cook without it still flies
            const auto player=std::ranges::find_if(loaded_character_draws,[](const auto& draw){return draw.player;});
            const bool ready=player!=loaded_character_draws.end()&&BuildBroomAvatar(data_root,loaded_vertices,*player,state.broom_avatar,true);
            HPVR_LOGI("[hpvr.quest.broom.avatar] status=%s body=%d vertices=%u frames=%u",ready?"READY":"MISSING",
                !state.broom_avatar.broom_only,state.broom_avatar.vertex_count,state.broom_avatar.frame_count);
        }
        auto loaded_texture_layers=geometry.texture_layers;
        if(HasCastleRewards(map_id)&&!LoadLockParticles(data_root,quest_census,player_start,player_start_yaw,
            geometry.texture_width,geometry.texture_height,loaded_textures,loaded_texture_layers,
            state.lock_texture_layer,state.lock_emitters))return reject("LOCK SPARKLES - MISSING OR INVALID TEXTURES/HP_FX.UTX");
        if(HasCastleRewards(map_id)&&!LoadWingFeatherTexture(data_root,geometry.texture_width,geometry.texture_height,
            loaded_textures,loaded_texture_layers,state.feather_texture_layer))return reject("FEATHER TEXTURE - SYSTEM/HPPARTICLE.U");
        if(DrawsSnailTrails(map_id)&&!LoadWingFeatherTexture(data_root,geometry.texture_width,geometry.texture_height,  // Lev2_Fire2
            loaded_textures,loaded_texture_layers,state.snail_texture_layer,true))return reject("SNAIL TRAIL TEXTURE");
        if(HasBroomHoopRings(map_id)&&!LoadBroomVisuals(data_root,geometry.texture_width,geometry.texture_height,
            loaded_textures,loaded_texture_layers,state.broom_visuals))return reject("BROOM VISUALS"); // Quidditch: snitch hoop trail Rings
        const auto map_vertex_count=geometry.map_vertices;
        float minimum_light=1.0F,maximum_light=0.0F;
        double accumulated_light=0.0;
        std::size_t shadow_vertices=0,highlight_vertices=0;
        for(std::uint32_t i=0;i<map_vertex_count;++i){
            const float light=PackedLightingLuminance(loaded_vertices[i].packed_light);
            minimum_light=std::min(minimum_light,light);maximum_light=std::max(maximum_light,light);
            accumulated_light+=light;shadow_vertices+=light<0.32F;highlight_vertices+=light>0.78F;
        }
        HPVR_LOGI("[hpvr.quest.lighting] status=CONTRAST_READY lights=%zu luminance_min=%.3f average=%.3f max=%.3f shadow_vertices=%zu highlight_vertices=%zu",
            world.lights.size(),minimum_light,accumulated_light/std::max(map_vertex_count,1U),maximum_light,shadow_vertices,highlight_vertices);
        const auto loaded_fixture_vertex_count=geometry.fixture_vertices;
        const auto loaded_fixture_actor_count=geometry.fixture_actors;
        const auto loaded_character_frame_vertex_count=geometry.character_frame_vertices;
        const auto loaded_animation_frame_count=geometry.animation_frames;
        QuestSpellTargets loaded_spell_targets;
        if(!loaded_spell_targets.SetTargets(geometry.targets))return reject("SPELL TARGETS");
        if(!RestoreCardGroundClearance(loaded_vertices,geometry.beans,loaded_collision_triangles))return reject("CARD GROUND CLEARANCE");
#if defined(HPVR_DEVELOPER_MAPS)&&defined(HPVR_PCVR)
        BenchRememberLevel(loaded_vertices,geometry.beans,quest_census,player_start,player_start_yaw);
#endif
        state.random_containers=RandomBeanContainers(quest_census);
        state.spawn_throws=LoadRetailSpawnThrows(quest_census,loaded_vertices,map_vertex_count,player_start_yaw,HasCastleRewards(map_id)&&!HasEndingScene(map_id));
        state.beans=std::move(geometry.beans);state.knights=std::move(geometry.knights);
        state.challenge.props=std::move(geometry.challenge_props);
        state.challenge.spell_absorbers=SpellAbsorberActors(quest_census,player_start,player_start_yaw,[&](std::string_view property,float fallback){
            return ClassDefaultFloat(data_root,"HProps.Knight",property,fallback);});  // collision cylinder from the class chain
        AttachSpellAbsorberDraws(state.challenge.spell_absorbers,state.challenge.props);
        state.retail_aim_cylinders=RetailAimCylinders(quest_census,player_start,player_start_yaw,[&](const std::string& cls,std::string_view property){
            return RetailClassDefault(data_root,cls,property);});
        state.prop_aim_triangles=std::move(geometry.prop_aim);
        world.flames=std::move(geometry.flames);world.glows=std::move(geometry.glows);
        wand::Hp1TexturedBspScene scene;
        scene.texture_layer_width=geometry.texture_width;scene.texture_layer_height=geometry.texture_height;
        scene.lightmap_width=geometry.lightmap_width;scene.lightmap_height=geometry.lightmap_height;
        scene.lightmap_rgba8=std::move(geometry.lightmaps);
        scene.decoded_lightmap_count=geometry.decoded_lightmaps;
        scene.decoded_texture_count=geometry.decoded_textures;scene.fallback_material_count=geometry.fallback_materials;
        std::uint32_t loaded_fire_texture_layer = 0;
        if (!AppendOwnedFireTexture(
                data_root, scene.texture_layer_width,
                scene.texture_layer_height, &loaded_textures,
                &loaded_texture_layers, &loaded_fire_texture_layer)) {
            return reject("FIRE TEXTURE");
        }
        // ParticleFX texture atlas layers (no-op unless the map draws world fx).
        AppendParticleFxAtlas(state.particle_fx_gpu,state.world_fx,data_root,
            scene.texture_layer_width,scene.texture_layer_height,loaded_textures,loaded_texture_layers);
        std::vector<WandGpuVertex> loaded_wand;
        if (!LoadOwnedWand(data_root, &loaded_wand)) {
            return reject("WAND MODEL - SYSTEM/HPBASE.U");
        }
        load_trace.Stage("PICKUPS_AND_WAND_READY");
        const auto symbol=wand::load_hp1_spell_profile(data_root/"system/HPBase.u",data_root/"Maps/Lev_Tut1.unr","FlipPattern","spellFlip");
        if(symbol.status!=wand::Hp1ProfileStatus::ok||symbol.template_points.size()<2)return reject("FLIPENDO PATTERN - SYSTEM/HPBASE.U");
        std::vector<std::array<float,2>> marker_pattern;
        for(const auto& point:symbol.template_points)marker_pattern.push_back({point.x,point.y});
        state.target_marker=BuildTargetMarkerBatch(marker_pattern);
        if(HasCastleRewards(map_id))for(unsigned i=0;i<2;++i){
            const auto profile=wand::load_hp1_spell_profile(data_root/"system/HPBase.u",data_root/"Maps/Lev_Tut3.unr",
                i?"LevPattern":"AlohoPattern",i?"SPELLLEV":"spellAloho");
            if(profile.status!=wand::Hp1ProfileStatus::ok)return reject("CHARMS SPELL PATTERN - SYSTEM/HPBASE.U");
            std::vector<std::array<float,2>> points;for(const auto& point:profile.template_points)points.push_back({point.x,point.y});
            state.charms_markers[i]=BuildTargetMarkerBatch(points);if(!state.charms_markers[i].valid())return reject("CHARMS SPELL MARKER");
        }
        // SpellShape_Incend / SpellShape_Lumos draw their own gesture, not the Flipendo rune.
        const auto later_marker=[&](unsigned slot,const char* lesson,const char* pattern,const char* spell){
            const auto profile=wand::load_hp1_spell_profile(data_root/"system/HPBase.u",data_root/"Maps"/lesson,pattern,spell);
            std::vector<std::array<float,2>> points;
            if(profile.status==wand::Hp1ProfileStatus::ok)for(const auto& point:profile.template_points)points.push_back({point.x,point.y});
            state.charms_markers[slot]=BuildTargetMarkerBatch(points);
            HPVR_LOGI("[hpvr.quest.target] pattern=%s status=%s",pattern,state.charms_markers[slot].valid()?"READY":"MISSING");
        };
        if(HasIncendioSpellProfile(map_id))later_marker(2,"Lev2_Inc_A.unr","IncendioPattern","spellIncendio");
        if(HasLumosSpellProfile(map_id))later_marker(3,lumos::kLessonMap.data(),lumos::kGesturePattern.data(),lumos::kProfileSpellClass.data());
        const auto sparkle=wand::load_hp1_p8_texture(data_root/"system/HPParticle.u",3);
        if(!state.target_marker.valid()||sparkle.status!=wand::Hp1ProfileStatus::ok||
            sparkle.object_name!="Sparkle_3"||sparkle.mips.empty()||
            sparkle.mips.front().width!=32||sparkle.mips.front().height!=32)return reject("SPELL SPARKLE TEXTURE - SYSTEM/HPPARTICLE.U");
        const auto marker_atlas=BuildTargetMarkerAtlas(sparkle.rgba8,32,32);
        if(marker_atlas.empty()||scene.texture_layer_width!=kTargetMarkerAtlasSize||
            scene.texture_layer_height!=kTargetMarkerAtlasSize||loaded_texture_layers>=kMaximumCombinedTextureLayers)return reject("TARGET MARKER ATLAS");
        state.target_marker_texture_layer=loaded_texture_layers++;
        loaded_textures.insert(loaded_textures.end(),marker_atlas.begin(),marker_atlas.end());
        HPVR_LOGI("[hpvr.quest.target] source=HPParticle.Les_SpellShape texture=Sparkle_3 pattern=FlipPattern particles=%zu draws_per_eye=1",
            kTargetMarkerParticles);
        if (!LoadFrontAssets(data_root,&state.frontend.assets,map_id)) {
            HPVR_LOGE("[hpvr.quest.frontend] status=ASSETS_FAILED error=%s",state.frontend.assets.error.c_str());
            SceneLoadTrace::Note(save_root,map_id,"MENU ASSETS: "+state.frontend.assets.error);
            return false;
        }
        { // owned hpdialog.int / pickup.int; the overlay is optional.
            std::string error;state.subtitle_panel={};state.subtitle_starts=state.audio.DialogueStarts();
            if(!subtitles::LoadStrings(data_root,&state.subtitle_strings,&error))
                HPVR_LOGE("[hpvr.quest.subtitle] status=STRINGS_MISSING error=%s",error.c_str());
        }
        state.smoke_texture_layer=loaded_texture_layers+state.frontend.assets.smoke;
        if(scene.texture_layer_width!=256 || scene.texture_layer_height!=256 ||
            !AppendFrontGeometry(state.frontend,loaded_vertices,loaded_textures,loaded_texture_layers,
                state.front_draws,state.front_vertex_count))return reject("MENU GEOMETRY");
        // ThrownRemembrall and Bludger meshes (script-assigned), after the HUD bake.
        if(IsRemChaseMap(map_id)&&(!LoadRemChaseVisual(data_root,kRemembrallMeshName,loaded_vertices,loaded_textures,loaded_texture_layers,state.remchase.remembrall_mesh)||
            !LoadRemChaseVisual(data_root,kBludgerMeshName,loaded_vertices,loaded_textures,loaded_texture_layers,state.remchase.bludger_mesh)))
            return reject("REMEMBRALL CHASE MESHES - SYSTEM/HPROPS.U");
        LoadFxProps(state.fx_props,data_root,map_id,quest_census,loaded_vertices,loaded_textures,loaded_texture_layers);
        LoadKnightHeads(state.knight_heads,data_root,state.challenge.props,loaded_vertices);
        if(map_id==kHogwartsReturnMapId){
            if(!LoadReturnScroll(data_root,loaded_vertices,loaded_textures,loaded_texture_layers,state.return_scroll))return reject("HEDWIG SCROLL MESH");
            state.front_vertex_count+=state.return_scroll.count;
        }
        if((map_id==kHogwartsReturnMapId||HasLumosChallengeRules(map_id)/*spellPeevesThrow*/)&&!LoadReturnApple(data_root,loaded_vertices,
            loaded_textures,loaded_texture_layers,state.return_apple))return false;
        if(map_id==kHogwartsReturnMapId&&!LoadReturnCracker(data_root,loaded_vertices,
            loaded_textures,loaded_texture_layers,state.return_cracker))return false;
        state.frontend.saves=save_root;
        for(const auto& bean:state.beans)if(bean.kind!=0)state.frontend.assets.non_bean_pickups.push_back(bean.actor_reference);
        state.frontend.progress.map_id=map_id;
        state.frontend.vr=ReadVrSettings(save_root.parent_path());
        state.frontend.RefreshSlots();
        load_trace.Stage("FRONTEND_READY_AUDIO_BEGIN");
        auto all_dialogue=world.cutscene_dialogue;
        for(const auto& page:state.frontend.assets.story)all_dialogue.push_back(page.voice);
        for(std::size_t i=0;i<state.frontend.assets.gameplay_audio.size();++i)
            if(i!=1)all_dialogue.push_back(state.frontend.assets.gameplay_audio[i]);
        if (!state.audio.Configure(world.ambient_sound,
                                   world.wand_trace_sound,
                                   world.wand_start_sound,
                                   world.spell_cast_sound,
                                   world.incantation_sound,
                                   world.spell_hit_sound,
                                   state.frontend.assets.gameplay_audio.at(1),
                                   all_dialogue,
                                   data_root / "Cache/Audio")) {
            HPVR_LOGE("[hpvr.quest.audio] status=CONFIGURE_REJECTED");
            return reject("AUDIO CONFIGURATION - CACHE/AUDIO");
        }
        load_trace.Stage("DIALOGUE_READY_MUSIC_BEGIN");
        state.ambient_position=world.ambient_position;state.ambient_radius=world.ambient_radius;state.ambient_volume=world.ambient_volume;
        state.ambient_loop_emitters=world.ambient_loop_emitters;
        if(!world.ambient_loops.empty()){
            // Drop only the emitters whose loop failed (MISSING_PCM); loop 0 is the primary PCM ambient.
            state.audio.ConfigureAmbientLoops(world.ambient_loops,world.ambient_mpeg_loops,data_root/"Cache/Audio");
            std::erase_if(state.ambient_loop_emitters,[&state](const AmbientLoopEmitter& e){return e.loop!=0&&!state.audio.AmbientLoopReady(e.loop);});
        }
        state.audio.SetAmbientLoopGain(InitialAmbientLoopGain(map_id,state.ambient_loop_emitters));
        if(!state.audio.ConfigureMusic(state.frontend.assets.music,data_root/"Cache/Audio"))return reject("MUSIC - CACHE/AUDIO");
        load_trace.Stage("MUSIC_READY");
        state.frog_sound=state.audio.DialogueClipCount();
        if(!state.audio.ConfigureTutorialFrog(state.frontend.assets.frog_pickup))return reject("FROG PICKUP SOUND");
        const auto card_sound=GameplayDialogueIndex(state.frontend.assets,"pickup_wizardcard2");
        if(!card_sound)return reject("CARD PICKUP SOUND");state.card_sound=*card_sound;
        if(!state.audio.ConfigureCardPickup(*card_sound))return reject("CARD PICKUP CHANNEL");
        if(map_id==kHogwartsReturnMapId){
            if(!state.audio.ConfigureScrollPickup(state.frontend.assets.scroll_pickup))return reject("SCROLL PICKUP SOUND");
        }
        if(map_id==kHogwartsReturnMapId||HasGroundsRuntime(map_id)){
            const auto appearance=GameplayDialogueIndex(state.frontend.assets,"wizardcard_rotate");
            if(!appearance||!state.audio.ConfigureCardAppearance(*appearance))return reject("CARD APPEARANCE CHANNEL");
        }
        const auto star_sound=GameplayDialogueIndex(state.frontend.assets,"pickup_star");
        if(!star_sound)return reject("STAR PICKUP SOUND");state.star_sound=*star_sound;
        const auto bean_sound=GameplayDialogueIndex(state.frontend.assets,"pickup11");
        if(!bean_sound||!state.audio.ConfigureBeanPickup(*bean_sound))return reject("BEAN PICKUP SOUND");
        HPVR_LOGI("[hpvr.quest.audio.pickup] sound=pickup11 channel=DEDICATED_RETRIGGER");
        state.audio.SelectMusic(0);
        // Authored mover/SpecialEvent sounds, positional loops, MusicEvent extras.
        // Every row, map 0 and the broom rows included: it owns the MusicEvents and all
        // authored AmbientSound loops, so the legacy loops below only run when it cannot load.
        if(SetupWorldAudio(data_root,map_package,quest_census,player_start,player_start_yaw,state.world_audio,state.audio,map_id))
            state.ambient_loop_emitters.clear();
        else HPVR_LOGE("[hpvr.quest.world_audio] status=DISABLED map=%u",map_id);
        // Rows with kMapAuthoredMoverSounds (maps 5, 6) play those through the mover cues; the
        // world-audio glue keeps the rest.
        // Outside chapter one (map 6 on) the tracker stays loaded for FailSound,
        // MoveAmbientSound and grid cues only; maps 5 and earlier keep the emptied tracker.
        // On row 6 this filtered tracker also plays the Spinner2 creak (ObserveWorldMover drives
        // AmbientActive) and FailSound.
        if(PlaysAuthoredMoverSounds(map_id)&&!UsesChapterOneRules(map_id))state.world_audio.fail_and_ambient_only=true;
        else if(PlaysAuthoredMoverSounds(map_id)){state.world_audio.movers=world_audio::MoverAudioTracker{};state.world_audio.mover_loops.clear();}
        ConfigureEffectPriorities(state.frontend.assets,state.audio); // per-clip mixer priorities
        load_trace.Stage("AUDIO_READY");
        HPVR_LOGI("[hpvr.quest.frontend] status=READY story_pages=14 save_slots=3 start=MAIN_MENU spell_lock=STORY");
        state.vertices = std::move(loaded_vertices);
        state.doors = std::move(loaded_doors);
        const auto challenge_topology = IsWalkingSpellMap(map_id)
            ? wand::load_hp1_bsp_topology(map_package) : wand::Hp1BspTopology{};
        const wand::Hp1ChallengeAbyssLighting abyss_lighting(challenge_topology, quest_census, map_id == 1);
        if (abyss_lighting.Enabled()) {
            auto footprints = abyss_lighting.RectangularFootprints();
            for (auto& rectangle : footprints) for (auto& value : rectangle) value *= kMetersPerUnrealUnit;
            // The original moving-column tops / walkable rim are at1008UU.
            //728UU is the lethal portal, not the visible top of the abyss.
            state.abyss_fog = MakeAbyssFogVolume(footprints, 1008.0F * kMetersPerUnrealUnit, 0.55F);
            const float c = std::cos(player_start_yaw), s = std::sin(player_start_yaw);
            state.abyss_scene_to_source = {-s,c,0,0, 0,0,1,0, -c,-s,0,0,
                -player_start.position_m[2],player_start.position_m[0],player_start.position_m[1],1};
            if (state.abyss_fog.count != 12) return reject("ABYSS FOG");
            HPVR_LOGI("[hpvr.quest.abyss.volume] source=AUTHORED_PORTAL_UNION rim=1008 rectangles=%u model=ANALYTIC_HEIGHT extra_passes=0",
                state.abyss_fog.count);
        }
        const auto source_point = [&](const GpuVertex& vertex) {
            auto point = RotateYaw({vertex.position[0], vertex.position[1], vertex.position[2]}, -player_start_yaw);
            for (std::size_t i = 0; i < 3; ++i) point[i] += player_start.position_m[i];
            return wand::Hp1BspVector{-point[2] / kMetersPerUnrealUnit,
                                      point[0] / kMetersPerUnrealUnit,
                                      point[1] / kMetersPerUnrealUnit};
        };
        state.dark_lights.clear();
        std::vector<SceneLight> positive_lights;
        for (const auto& light : world.lights) {
            if (light.intensity < 0) {if (!light.special) state.dark_lights.push_back(light);}
            else positive_lights.push_back(light);
        }
        std::size_t relit_mover_vertices = 0, relit_fixture_vertices = 0;
        if (!state.dark_lights.empty()) {
            const auto fixture_end = std::size_t(map_vertex_count) + loaded_fixture_vertex_count;
            if (fixture_end > state.vertices.size()) return reject("FIXTURE VERTICES");
            for (std::size_t i = map_vertex_count; i < fixture_end; ++i) {
                auto& vertex = state.vertices[i];
                const std::array<float, 3> position{vertex.position[0], vertex.position[1], vertex.position[2]};
                const bool affected = std::ranges::any_of(state.dark_lights, [&](const auto& light) {
                    const auto delta = SubtractVector(position, light.position);
                    return DotVector(delta, delta) < light.radius * light.radius;
                });
                if (affected && !vertex.has_lightmap) {
                    vertex.packed_light = PackAuthoredLighting(position, world.lights);
                    ++relit_fixture_vertices;
                }
            }
        }
        const auto courtyard = CourtyardAmbient(map_id, quest_census);
        for(auto& door:state.doors){
            const auto all=std::span<const GpuVertex>(state.vertices);
            if(door.first_vertex>all.size()||door.vertex_count>all.size()-door.first_vertex)return reject("DOOR VERTICES");
            door.two_sided=mover_visibility::MoverNeedsTwoSided(all.subspan(door.first_vertex,door.vertex_count));
            // C45 caches treated bDarkLight as positive. Rebuild only this
            // small immutable base; the shader subtracts darkness at the
            // brush's current world position, not its saved starting height.
            relit_mover_vertices += RelightMover(door, world.lights, positive_lights, !state.dark_lights.empty(), courtyard, state.vertices);
        }
        PrepareDynamicLightTiles(map_package, scene.lightmap_width, scene.lightmap_height, player_start, player_start_yaw, &state.dynamic_light);
        if (std::ranges::any_of(state.dynamic_light.source.lights, &wand::Hp1DynamicLight::trigger)) state.world_fx.draw_light_glows = false;  // the walls light up instead
        JoinKnightHeads(state.knight_heads, state.challenge.props, true);
        const auto relight = RelightStyledActors(map_id, quest_census, world.lights, state.challenge.props,
            loaded_character_draws, state.vertices);
        JoinKnightHeads(state.knight_heads, state.challenge.props, false);
        HPVR_LOGI("[hpvr.quest.actor.light] special_lights=%td props=%zu characters=%zu vertices=%zu",
            std::ranges::count(world.lights, true, &SceneLight::special), relight.props, relight.characters, relight.vertices);
        HPVR_LOGI("[hpvr.quest.darklight.movers] lights=%zu base_vertices=%zu fixtures=%zu dynamic=VERTEX_RADIAL extra_passes=0",
            state.dark_lights.size(), relit_mover_vertices, relit_fixture_vertices);
        std::size_t abyss_fixture_vertices = 0, abyss_mover_vertices = 0;
        if (abyss_lighting.Enabled()) {
            const auto fixture_end = std::size_t(map_vertex_count) + loaded_fixture_vertex_count;
            if (fixture_end > state.vertices.size()) return reject("FIXTURE VERTICES");
            for (std::size_t i = map_vertex_count; i < fixture_end; ++i) {
                auto& vertex = state.vertices[i];
                if (vertex.has_lightmap) continue;
                const auto light = abyss_lighting.AttenuatePacked(vertex.packed_light, source_point(vertex));
                abyss_fixture_vertices += light != vertex.packed_light ? 1U : 0U;
                vertex.packed_light = light;
            }
            // The authored moving columns start above this volume (bottom880,
            // fade top792UU). Do not bake darkness into a moving brush's base.
            for (const auto& door : state.doors)
                for (std::size_t i = door.first_vertex; i < std::size_t(door.first_vertex) + door.vertex_count; ++i)
                    abyss_mover_vertices += abyss_lighting.Visibility(source_point(state.vertices[i])) < 1.0F ? 1U : 0U;
            HPVR_LOGI("[hpvr.quest.abyss] zone=3 portal=%.1f fade_top=%.1f polygons=%zu fixtures=%zu mover_vertices_in_band=%zu extra_passes=0",
                abyss_lighting.PortalHeight(), abyss_lighting.FadeTop(), abyss_lighting.PolygonCount(),
                abyss_fixture_vertices, abyss_mover_vertices);
        }
        LightKnightHeads(state.knight_heads, state.challenge.props, state.vertices);  // after every light pass
        for(const auto& door:state.doors)if(door.tag=="fgsec1"||door.tag=="fgsec2"){
            std::vector<GpuVertex> solid(state.vertices.begin()+door.first_vertex,
                state.vertices.begin()+door.first_vertex+door.vertex_count);
            auto extra=BuildCollisionTriangles(solid,static_cast<std::uint32_t>(solid.size()));
            auto& walls=door.tag=="fgsec1"?state.closed_secret_wall:state.closed_reward_wall;
            walls.insert(walls.end(),extra.begin(),extra.end());
        }
        state.children = std::move(world.children);
        state.map_vertex_count = map_vertex_count;
        state.fixture_vertex_count = loaded_fixture_vertex_count;
        state.fixture_actor_count = loaded_fixture_actor_count;
        state.character_frame_vertex_count =
            loaded_character_frame_vertex_count;
        state.animation_frame_count = loaded_animation_frame_count;
        state.current_animation_frame = 0;
        state.animation_elapsed_seconds = 0.0F;
        state.effects_clock.Reset();
        state.wand_vertices = std::move(loaded_wand);
        state.glow_vertices = BuildRadialGlowDiscVertices();
        state.character_draws = std::move(loaded_character_draws);
        state.spell_targets = std::move(loaded_spell_targets);
        state.collision_triangles =
            std::move(loaded_collision_triangles);
        state.script_triggers = std::move(world.triggers);
        if(map_id==0)LoadTutorialDoors(state.doors,state.vertices,state.script_triggers,state.collision_triangles,state.tutorial_doors);
        state.flames = std::move(world.flames);
        state.torch_winds=LoadTorchWinds(quest_census,state.flames,player_start,player_start_yaw);
        if(!state.torch_winds.empty())HPVR_LOGI("[hpvr.quest.torch_wind] torches=%zu",state.torch_winds.size());
        state.glows = std::move(world.glows);
        state.script_actor_count = world.actor_count;
        state.script_event_edge_count = world.event_edge_count;
        state.authored_light_count = world.lights.size();
        state.intro_cutscene = std::move(world.intro_cutscene);
        state.initial_intro=state.intro_cutscene;
        // pigs/goat/H2Hagrid scripts and mover-carried nav points (empty on maps 0-5).
        if(!LoadNpcRuntime(quest_census,player_start,player_start_yaw,state.character_draws,map_id,state.npcs))return reject("NPC CONTROLLERS");
        // BlockAll/BlockPlayer volumes of the rows without a controller for them.
        state.block_volumes.clear();
        if(UsesBlockVolumes(map_id)){
            auto volumes=LoadBlockVolumes(quest_census,player_start,player_start_yaw,!UsesPreDungeonBlockAll(map_id));
            if(!volumes)return reject("BLOCKING VOLUMES");
            state.block_volumes=std::move(*volumes);ReportBlockVolumes(state.block_volumes,state.doors,map_id);
        }
        if(map_id==kHogwartsReturnMapId){
            ReturnMetadata metadata;
            const auto navigation=wand::inspect_hp1_navigation(data_root/descriptor->package_path);
            if(!LoadReturnMetadata(quest_census,player_start,player_start_yaw,metadata))return reject("RETURN MAP METADATA");
            if(!ResolveReturnRoutes(quest_census,navigation,player_start,player_start_yaw,metadata))return reject("PEEVES FLIGHT ROUTES");
            if(!ConfigureReturnPeeves(state.hogwarts_return,metadata,state.character_draws))return reject("PEEVES CONFIGURATION");
            if(!ConfigureReturnMalfoy(quest_census,player_start,player_start_yaw,state.character_draws,state.return_duel))return reject("MALFOY DUEL CONFIGURATION");
            if(!LoadReturnOwls(quest_census,navigation,player_start,player_start_yaw,state.hogwarts_return.owls))return reject("HEDWIG FLIGHT ROUTES");
            for(const auto& owl:state.hogwarts_return.owls)state.frontend.assets.non_bean_pickups.push_back(owl.actor);
            HPVR_LOGI("[hpvr.quest.return.owl] owls=%zu",state.hogwarts_return.owls.size());
            state.harry_actor=metadata.harry_actor;
        }
        // Lev3_Lumos tut3peeves2 (waitforTriggerLumos). Same flight legs as map 4
        // (firstPath/stationDestination, baseStation AIdata, exit path). A cache without the
        // Peeves draw (older cook) keeps the PEEVES_STUB arena fallback.
        state.lumos_peeves={};state.lumos_peeves_loaded=false;
        if(HasLumosChallengeRules(map_id)&&map_id!=kHogwartsReturnMapId){
            ReturnMetadata metadata;
            const auto navigation=wand::inspect_hp1_navigation(data_root/descriptor->package_path);
            if(!LoadReturnMetadata(quest_census,player_start,player_start_yaw,metadata,true))return reject("LUMOS PEEVES METADATA");
            if(std::ranges::any_of(state.character_draws,[&](const auto& a){return a.actor_reference==metadata.peeves_actor;})){
                if(!ResolveReturnRoutes(quest_census,navigation,player_start,player_start_yaw,metadata))return reject("LUMOS PEEVES FLIGHT ROUTES");
                if(!ConfigureReturnPeeves(state.lumos_peeves,metadata,state.character_draws))return reject("LUMOS PEEVES CONFIGURATION");
                state.lumos_peeves_loaded=true;
            }
            HPVR_LOGI("[hpvr.quest.lumos.peeves] actor=%d status=%s patrol_legs=%zu",metadata.peeves_actor,
                state.lumos_peeves_loaded?"BATTLE":"PEEVES_STUB",state.lumos_peeves.route.patrol.size());
        }
        state.lumos_patrol={};
        if(HasLumosChallengeRules(map_id)||HasAmbientPatrol(map_id))(void)LoadPatrolWalkers(quest_census,player_start,player_start_yaw,state.character_draws,state.lumos_patrol);
        if(HasAmbientPatrol(map_id))(void)LoadPassingStudents(quest_census,player_start,player_start_yaw,state.character_draws,state.children,state.passing_zones);
        if(IsWalkingSpellMap(map_id)){
            if(!LoadChallengeMetadata(quest_census,player_start,player_start_yaw,state.challenge,descriptor->counts.challenge_scenes,
                HasReturnBattle(map_id)||HasGroundsRuntime(map_id)||UsesSharedLevelExit(map_id),UsesSharedLevelExit(map_id),
                UsesRetailDispatcherDelays(map_id)))return reject("CHALLENGE METADATA");
            // Map 7: TriggerReportCard0 fires from Sprout's cutscene only.
            if(const auto n=ApplyMapTouchPolicy(state.challenge.graph,ReportCardIsTriggerOnly(map_id)))
                HPVR_LOGI("[hpvr.quest.travel] report_card_touch=OFF nodes=%zu",n);
            BindMoverAuthoring(state.doors,quest_census);
            // HPBase.ElevatorTrigger -> Engine.ElevatorMover.MoveKeyframe (Lev4_Sneak2 room-4 weights).
            if(!UsesChapterOneRules(map_id)&&!LoadElevatorRuntime(quest_census,state.doors,state.elevators))return reject("ELEVATOR MOVERS");
            if(HasGroundsRuntime(map_id)){
                if(!LoadGroundsMetadata(quest_census,player_start,player_start_yaw,state.character_draws,state.collision_triangles,state.grounds,
                    descriptor->counts,state.harry_actor))return reject("GROUNDS PATROLS AND ENEMIES");
                // The same patrol and Snail classes walk Lev2_HogFront: a blocked
                // walker slides (it froze) and a snail that hit Harry goes back to its last point.
                state.grounds.slide_blocked=map_id==kHogwartsFront3MapId||map_id==kHogwartsGroundsMapId;
                state.grounds.touch_reverses=state.grounds.touch_reverses||map_id==kHogwartsGroundsMapId;
                // HF2's 95 BlockAll fences close the cut-down hub.
                if(UsesBlockAllFences(map_id)&&!AppendBlockAllFences(quest_census,player_start,player_start_yaw,state.collision_triangles))return reject("BLOCKALL FENCES");
                BindGroundsScripts(state.challenge,quest_census);
                BindGroundsSpeakers(state.grounds,state.challenge,state.harry_actor);
                state.initial_grounds=state.grounds;
                // HF2 retail cutscene pacing and bBlockPlayers props.
                if(grounds_profile::UsesRetailCutscenePacing(map_id))(void)BindHogFront2CutscenePacing(state.challenge,quest_census,data_root,state.harry_actor,state.character_draws);
                if(grounds_profile::UsesPropBlockers(map_id))state.prop_blockers=LoadPropBlockers(quest_census,player_start,player_start_yaw,data_root);
            }
            // Lev3_PreDungeon's 27 BlockAll (bench rows, table legs, balcony and
            // stair edges, the chimney column by the secret shaft) as static walking walls.
            // BlockPlayer0 (the portrait hole, Fred stands inside it) stays out.
            if(UsesPreDungeonBlockAll(map_id)&&!AppendBlockAllFences(quest_census,player_start,player_start_yaw,state.collision_triangles))return reject("BLOCKALL FENCES");
            // Validate the story walk, take Harry from the census,
            // drop the dead CutScene2 and resolve McGonagall's Emotes[] clip (row 10).
            if(map_id==hogfront3::kMapId){
                hogfront3::Profile profile;
                if(!InspectHogFront3(quest_census,profile))return reject("HOGWARTS FRONT II PROFILE");
                state.harry_actor=profile.harry;
                state.placed_spawn=PlacedHarrySpawn(profile,state.character_draws,player_start_yaw);
                if(profile.spawn_from_placed_harry&&!state.placed_spawn.valid)return reject("HOGWARTS FRONT II HARRY SPAWN");
                (void)DropHogFront3DeadScene(state.challenge,profile);
                (void)BindHogFront3Emotes(state.challenge,quest_census,state.character_draws);
                (void)BindHogFront3CutsceneCast(state.challenge,quest_census,state.character_draws,state.harry_actor);
                (void)MarkHogFront3WalkTouches(state.challenge,quest_census,profile,player_start_yaw);
            }
            // snails/tentacula reuse the grounds controllers; the
            // other creatures run in Fire2Runtime. Row 11 is not a kMapGrounds row
            // (no opening scene, no merchant, own FIRE2 bank after the grounds bank).
            if(map_id==fire2::kMapId){
                if(!LoadGroundsMetadata(quest_census,player_start,player_start_yaw,state.character_draws,state.collision_triangles,state.grounds,
                    kFire2GroundsExpectations,state.harry_actor,false))return reject("FOREST EDGE PATROLS");
                state.initial_grounds=state.grounds;
                BindGroundsScripts(state.challenge,quest_census);
                if(!LoadFire2Metadata(quest_census,player_start,player_start_yaw,state.character_draws,state.collision_triangles,state.fire2))return reject("FOREST EDGE CREATURES");
                state.initial_fire2=state.fire2;
            }
            // Lev2_fire1's Hog2.Snail patrols run the grounds walkers
            // (patrol, slime trail, touch damage, Flipendo stun); the director keeps
            // its tentacula and doxies, fire1::Level its crabs. GROUNDS field last in the bank.
            if(HasGroundsSnails(map_id)){
                if(!LoadGroundsSnails(map_id,quest_census,player_start,player_start_yaw,state.character_draws,state.collision_triangles,
                    state.grounds,state.harry_actor))return reject("SNAIL PATROLS");
                state.initial_grounds=state.grounds;
                HPVR_LOGI("[hpvr.quest.grounds.snails] map=%u snails=%zu points=%zu",map_id,state.grounds.walkers.size(),state.grounds.points.size());
            }
            // Standing Hog2.Snails on the grounds snail controller, without the grounds
            // runtime (Lev3_Troll's Endgame alcove Snail0). No bank: a checkpoint restarts them.
            if(HasStandaloneSnails(map_id)){
                if(!LoadStandaloneSnails(quest_census,state.character_draws,state.grounds))return reject("STANDALONE SNAILS");
                ResetStandaloneSnailPoses(state.grounds,state.character_draws);
                state.initial_grounds=state.grounds;
            }
            if(map_id==1)SetBridgeProfessor(state.character_draws,false);
            // Baron maps (dungeonb::Director): Engine.BlockAll walls are static collision,
            // added before collision_base like the HF2 fences (Lev3_DungeonB: the two CT_Box
            // walls of Snape's classroom aisle, BlockAll0/1 at X -2432).
            const auto dungeonb_layout=HasDungeonRuntime(map_id)?dungeonb::Layout{}:dungeonb::BuildLayout(quest_census);
            if(dungeonb_layout.ok&&!dungeonb_layout.block_alls.empty()&&
               !AppendBlockAllFences(quest_census,player_start,player_start_yaw,state.collision_triangles))return reject("BLOCKALL FENCES");
            // no-op unless the census has gargoyles or Lumos spellTriggers.
            if(!LoadLumosScene(quest_census,player_start,player_start_yaw,state.doors,state.vertices,state.lumos))
                return reject("LUMOS REVEALS");
            BindLumosPlatformsToWorldFx(state.lumos,state.world_fx);  // world_fx draws the shimmer
            state.initial_lumos=state.lumos;
            for(auto& actor:state.character_draws)if(AsciiFold(actor.class_name)==gargoyle::kClass)
                PoseLumosGargoyle(actor,gargoyle::Current({}));
            if(!state.challenge.zones.Load(challenge_topology,quest_census))return reject("CHALLENGE ZONES");
            if(map_id==kFlipendoChallengeMapId)HonorTouchBoxes(quest_census,state.challenge,player_start_yaw);
            // Retail possesses the placed Harry; his scripted walks touch their triggers.
            if(UsesPlacedHarrySpawn(map_id)){
                state.placed_spawn=FlowPlacedSpawn(quest_census,state.character_draws,state.harry_actor,player_start_yaw);
                HPVR_LOGI("[hpvr.quest.flow] status=%s harry=%d feet=%.2f,%.2f,%.2f yaw=%.3f captured_walks=%u",state.placed_spawn.valid?"PLACED_SPAWN":"PLAYER_START_SPAWN",
                    state.harry_actor,state.placed_spawn.feet[0],state.placed_spawn.feet[1],state.placed_spawn.feet[2],state.placed_spawn.yaw,
                    MarkCapturedWalkTriggers(state.challenge,state.harry_actor,state.placed_spawn.feet));
            }
            state.challenge.source_origin={player_start.position_m[0],player_start.position_m[1],player_start.position_m[2]};
            state.challenge.source_yaw=player_start_yaw;
            state.challenge.collision_base=state.collision_triangles.size();
            for(const auto& door:state.doors){
                std::vector<GpuVertex> mesh(state.vertices.begin()+door.first_vertex,state.vertices.begin()+door.first_vertex+door.vertex_count);
                state.challenge.mover_triangles.push_back(BuildCollisionTriangles(mesh,door.vertex_count));
            }
            state.intro_cutscene.playing=false;
            RebuildChallengeCollision();
            if(HasCharmsScene(map_id)&&!LoadCharmsMetadata(data_root,quest_census,player_start,player_start_yaw,
                state.challenge.props,state.charms,&state.vertices,HasWalkingSpellLesson(map_id),descriptor->counts.charms_blocks,
                HasLumosSpellProfile(map_id)?charms::kLumosLessons:charms::RequiredLessons(map_id==kCharmsTrainingMapId)))  // Lumos lesson
                return reject("CHARMS SCENE LAYOUT");
            if(map_id==3)BindCharmsKnightTargets(state.challenge,quest_census,player_start,player_start_yaw);
            if(HasCreatureRuntime(map_id)){
                // Director census with BSP zones for pain volumes.
                if(!LoadCreatureMetadata(quest_census,player_start,player_start_yaw,state.character_draws,
                    LoadMoverAttachments(quest_census),state.creatures,&challenge_topology,creature_sys::CreatureOwnerRow{map_id}))return reject("PLANTS AND CREATURES");  // row owner filter
            }
            // fire1::Level after the creature runtime (tentacula/doxies/BlockAll stay there;
            // the FireCrabs and pain zones are fire1's alone: creature_sys::CreatureOwnerOf, quest_creature_owners.h).
            if(HasFire1Runtime(map_id)){
                if(!LoadFire1Scene(state.fire1,quest_census,challenge_topology.zone_actor_references,
                    {player_start.position_m[0],player_start.position_m[1],player_start.position_m[2]},player_start_yaw))
                    return reject("FIRE1 SEEDS AND HAZARDS");
                // Boulders cooked as character draws already reach Trigger0/1 through the class-proximity loop.
                state.fire1.level.report_boulder_triggers=std::ranges::none_of(state.character_draws,
                    [](const auto& a){return AsciiFold(a.class_name)=="harrypotter.boulder";});
                state.initial_fire1=state.fire1;
                // EMOTE "(Wave)" names Hagrid's Emotes[] entry, not a clip (baseChar.DoEmoteLine).
                HPVR_LOGI("[hpvr.quest.fire1] emote_lines=%u",BindHogFront3Emotes(state.challenge,quest_census,state.character_draws));
            }
            // Lev3_Intro rules the generic graph does not express (exit/sale touch, KeyNum door).
            if(map_id==kLev3IntroMapId&&!LoadLev3IntroRuntime(quest_census,state.challenge,state.doors,&state.lev3_intro))
                return reject("LEV3 INTRO STORY");
            // Retail possesses the placed harry0: a new game or arrival starts there.
            if(map_id==kLev3IntroMapId){
                state.placed_spawn=Lev3IntroPlacedSpawn(state.lev3_intro.census,state.character_draws,player_start_yaw);
                if(!state.placed_spawn.valid)return reject("LEV3 INTRO HARRY SPAWN");
            }
            if(HasDungeonRuntime(map_id)&&!LoadDungeonScene(quest_census,challenge_topology,player_start,player_start_yaw,state.dungeon))
                return reject("DUNGEON LAYOUT");
            // Barons, ghost doors, ingredients, pain zones (any Baron map).
            state.dungeonb=dungeonb::Director{};
            // Lev3_Dungeon (kMapDungeon) runs its own Baron in dungeon::Runtime.
            if(const auto& layout=dungeonb_layout;layout.ok){  // built once above (empty on kMapDungeon rows)
                if(!state.dungeonb.Load(layout))return reject("DUNGEON GHOSTS AND INGREDIENTS");
                state.dungeonb_frame={player_start,player_start_yaw};
                state.dungeonb.SetStunSeconds(BaronStunSeconds(state.character_draws));
                HPVR_LOGI("[hpvr.quest.dungeonb] status=LOADED barons=%zu proximity=%zu pickups=%zu",
                    layout.barons.size(),layout.proximity_triggers.size(),layout.pickups.size());
            }
            state.initial_dungeonb=state.dungeonb;
            // Cloak player plus Filch/Mrs Norris guards (Hub4 sneak classes).
            if(IsSneakQuestMap(map_id)){
                if(!LoadSneakRuntime(state.sneak,quest_census,state.character_draws,
                    {player_start.position_m[0],player_start.position_m[1],player_start.position_m[2]},player_start_yaw))
                    return reject("SNEAK GUARDS AND CLOAK");
                state.sneak.floors.Load(challenge_topology,wand::inspect_hp1_package_link_table(map_package));
                HPVR_LOGI("[hpvr.quest.sneak] floors=%zu rug=%zu wood=%zu",state.sneak.floors.size(),
                    state.sneak.floors.Count(sneak::Surface::Rug),state.sneak.floors.Count(sneak::Surface::Wood));
                state.initial_sneak=state.sneak;
                // hub4Peeves flyby: row 23 CutScene5, row 22 CutScene1 `Trigger Peeves` (HPath_A0 -> basestation2).
                LoadHub4Peeves(quest_census,state.character_draws,state.hub4_peeves);
                RouteHub4Peeves(quest_census,wand::inspect_hp1_navigation(data_root/descriptor->package_path),player_start,player_start_yaw,state.sneak,state.hub4_peeves);
                HPVR_LOGI("[hpvr.quest.sneak] story_cast_tracks=%zu",BindSneakStoryCastClips(state.challenge,quest_census,state.character_draws));
                HPVR_LOGI("[hpvr.quest.sneak] guards=%zu",state.sneak.session.world().guards().size());
            }
            if(HasPathWalks(map_id))state.path_walks=LoadPathWalks(quest_census,state.character_draws,player_start,player_start_yaw);
            if(HasFluffyBoss(map_id)){ // Fluffy boss, flute and BlockPlayer fence
                // Retail reshuffles the (Listen, Sleep) pairs on every load, not on a restore.
                static std::uint32_t fluffy_loads=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&state)>>4U);
                if(const int seed=HPVR_PERF_SWITCH("seed",0))fluffy_loads=static_cast<std::uint32_t>(seed);  // picture tests: the same fight every run
                fluffy_loads=fluffy_loads*1664525U+1013904223U;const auto seed=fluffy_loads|1U;
                if(!ConfigureFluffyScene(quest_census,player_start,player_start_yaw,state.character_draws,seed,state.fluffy))return reject("FLUFFY ENCOUNTER");
                LoadFluffyHeads(state.fluffy_poser,data_root,state.character_draws,state.vertices.empty()?loaded_vertices:state.vertices,
                    state.fluffy.level.level.fluffy_actor);
                state.initial_fluffy=state.fluffy;
                HPVR_LOGI("[hpvr.quest.fluffy] blockers=%zu exit=%s",state.fluffy.level.level.blockers.size(),state.fluffy.level.level.exit_stem.c_str());
            }
            // Lev5_Chess: board and piece cast.
            if(HasChessBoard(map_id)){std::string chess_error;
                if(!LoadChessMetadata(quest_census,player_start,player_start_yaw,state.character_draws,state.chess,&chess_error)){
                    HPVR_LOGE("[hpvr.quest.chess] status=REJECTED error=%s",chess_error.c_str());return reject("CHESS BOARD");}
                HPVR_LOGI("[hpvr.quest.chess] status=LOADED pieces=%zu board=%d",state.chess.piece_references.size(),state.chess.board_reference);
                // baseChar Cut*Anim loops for every scene of the map (Tut1Ron0 hurt on the ground).
                unsigned cut_anims=BindChessCutAnims(state.intro_cutscene,quest_census,state.character_draws);
                (void)BindChessCutAnims(state.initial_intro,quest_census,state.character_draws);
                for(auto& [cut_ref,cut_scene]:state.challenge.scenes)cut_anims+=BindChessCutAnims(cut_scene,quest_census,state.character_draws);
                HPVR_LOGI("[hpvr.quest.chess] cut_anims=%u",cut_anims);}
            // Lev5_Final finale controllers bound to the census.
            if(HasFinaleRuntime(map_id)){
                std::string finale_error;
                if(!LoadFinaleScene(data_root,map_package,quest_census,QuestLevelStem(descriptor->package_path),player_start,player_start_yaw,state.finale,&finale_error)||
                   !BindFinaleActors(state.finale,quest_census,state.doors,&finale_error)){
                    HPVR_LOGE("[hpvr.quest.finale] status=REJECTED error=%s",finale_error.c_str());return reject("FINALE LEVEL");}
                state.initial_finale=state.finale;
                state.challenge.graph.SetStoryBookInterludes(InterludeStoryBook(map_id)!=0);  // book 6 before Snapes_Office
                state.story_flow={};
                // Mirror0 collides with nothing (bCollideActors/bBlockPlayers/bProjTarget False on the
                // instance); Flipendo finds it through the finale targets, so its brush adds no collision.
                if(const auto m=static_cast<std::size_t>(state.finale.mirror_door);state.finale.mirror_door>=0&&m<state.challenge.mover_triangles.size())
                    state.challenge.mover_triangles[m].clear();
                HPVR_LOGI("[hpvr.quest.finale] status=READY targets=%zu blocks=%zu columns=%zu",state.finale.targets.size(),
                    state.finale.block_boxes.size(),state.finale.runtime.columns.size());
            }
            // Snapes_Office: level check, the bean meshes the barrage draws, and the
            // StoryBook 16 relay held for FEBook.EndGame (CompleteStoryBook drops its ChangeLevel).
            if(HasEndingScene(map_id)){std::string ending_error;
                if(!LoadEndingScene(quest_census,player_start,player_start_yaw,state.beans,&state.collision_triangles,state.ending,&ending_error)){
                    HPVR_LOGE("[hpvr.quest.ending] status=REJECTED error=%s",ending_error.c_str());return reject("ENDING SCENE");}
                state.challenge.graph.SetStoryBookInterludes(true);
                if(const auto bounce=GameplayDialogueIndex(state.frontend.assets,"bean_bounce"))state.ending.bounce_sound=static_cast<unsigned>(*bounce);
                HPVR_LOGI("[hpvr.quest.ending] status=READY beans=%zu dispatchers=%u cabinet_doors=%u music=%u fade_in=%d credits=%zu bounce=%d",
                    state.ending.level.beans.size(),state.ending.level.dispatchers,state.ending.level.cabinet_doors,state.ending.level.music_events,
                    state.ending.level.delay_level_fade_in?1:0,state.frontend.assets.credits.size(),state.ending.bounce_sound?1:0);
            }
            if(HasCharmsScene(map_id)||HasCreatureRuntime(map_id)||state.lev3_intro.active||HasFluffyBoss(map_id)||HasChessBoard(map_id)/*BlockAll*/||HasFinaleRuntime(map_id)/*columns, gargoyles*/)RebuildChallengeCollision();
            if(HasSnareRoom(map_id)){
                std::string error;
                if(!LoadSnareScene(data_root,quest_census,player_start,player_start_yaw,state.snare,&error)){
                    HPVR_LOGE("[hpvr.quest.snare] status=REJECTED reason=%s",error.c_str());return reject("DEVILS SNARE ROOM");}
                BindSnareSceneClips(state.snare,state.character_draws);
                const auto cast=BindSnareCutsceneCast(state.challenge,quest_census,state.character_draws,state.harry_actor);
                HPVR_LOGI("[hpvr.quest.snare] cutscene_cast tracks=%u class_speed=%u",cast.tracks,cast.class_speed);
                state.initial_snare=state.snare;
                HPVR_LOGI("[hpvr.quest.snare] status=READY snares=%zu kids=%zu walls=%zu movers=%zu owned_rig=%d kid_heads=%u exit=%s",
                    state.snare.report.snares,state.snare.report.kids,state.snare.report.blockers,state.snare.report.movers,
                    state.snare.report.owned_rig?1:0,state.snare.report.kid_heads,state.snare.room.exit_stem().c_str());
            }
            // patrol loop, gnome ambush and Fred's sale, from the census.
            if(IsPreDungeonQuestMap(map_id)){
                if(!LoadPreDungeonRuntime(quest_census,player_start,player_start_yaw,state.predungeon))return reject("PREDUNGEON PATROLS AND GNOMES");
                state.predungeon_sale={};state.predungeon_sale.merchant=state.predungeon.metadata.sale.merchant;
                state.predungeon_sale.sale_price=state.predungeon.metadata.sale.price;state.predungeon_sale.sale_scene=state.predungeon.metadata.sale.scene_tag;
            }
            // Tut1Gnome homes and safespots; without them the direct chase stays.
            state.gnome_pack={};state.loose_beans.Clear();
            if(!IsPreDungeonQuestMap(map_id))(void)LoadGnomePack(quest_census,player_start,player_start_yaw,state.character_draws,state.gnome_pack);
            // Troll chapter layout (chase chain, washroom, Ron steps).
            if(HasTrollChapter(map_id)){std::string error;
                if(!LoadTrollChapterRuntime(map_id,quest_census,player_start,player_start_yaw,state.troll,&error,&state.character_draws)){  // clip lengths
                    HPVR_LOGE("[hpvr.quest.troll] status=LAYOUT_REJECTED error=%s",error.c_str());return reject("TROLL CHAPTER LAYOUT");}
                HPVR_LOGI("[hpvr.quest.troll] status=READY pre=%d chase=%d",state.troll.pre,state.troll.chase);
                if(state.troll.chase){  // a broken sink stops blocking
                    state.breakable_collision=BindPropCollision("hprops.trollthrowsink",state.challenge.props,state.vertices,state.collision_triangles);
                    HPVR_LOGI("[hpvr.quest.troll] sink_collision=%zu",state.breakable_collision.size());}
                // PreTroll: spawn at the placed Harry1, captured-walk/box/pawn triggers.
                if(state.troll.pre){
                    state.placed_spawn=PreTrollPlacedSpawn(state.troll,state.character_draws,player_start_yaw);
                    if(!state.placed_spawn.valid)return reject("PRETROLL HARRY SPAWN");
                    HPVR_LOGI("[hpvr.quest.troll] status=PRETROLL_TRIGGERS marked=%u",MarkPreTrollTriggers(state.challenge,quest_census,state.troll,player_start_yaw,state.placed_spawn.feet));
                }}
#if HPVR_ENABLE_QUIDDITCH_RUNTIME // map 13 Quidditch match (campaign flag kMapQuidditch)
        }else if(HasQuidditchMatch(map_id)){  // Lev2_Quid1 and Lev3_Quid2
            if(!LoadQuidditchMatch(data_root,quest_census,player_start,player_start_yaw,state.quidditch,map_id,
                   [&state](std::string_view line){
                       const auto index=GameplayDialogueIndex(state.frontend.assets,std::string(line));
                       return index?state.audio.DialogueDurationSeconds(*index):0.0F;})||
               !LoadChallengeMetadata(quest_census,player_start,player_start_yaw,state.challenge,quidditch::QuidditchCutsceneCount(map_id)/* row counts (5 scenes on map 21) */,
                   false,false,UsesRetailDispatcherDelays(map_id)))return reject("QUIDDITCH MATCH METADATA");
            BindMoverAuthoring(state.doors,quest_census);
            state.quidditch.foliage=QuidditchFoliageCards(state.vertices,state.map_vertex_count);
            state.challenge.collision_base=state.collision_triangles.size();
            for(const auto& door:state.doors){
                std::vector<GpuVertex> mesh(state.vertices.begin()+door.first_vertex,state.vertices.begin()+door.first_vertex+door.vertex_count);
                state.challenge.mover_triangles.push_back(BuildCollisionTriangles(mesh,door.vertex_count));
            }
            // CutScene0 (bLevelLoadStarts) is restarted through the challenge
            // scene table at BeginLevel (StartQuidditchIntro), so its three
            // `Trigger GameReferee` lines drive the referee state chain.
            state.intro_cutscene.playing=false;
            RebuildChallengeCollision();
#endif
        }else if(IsBroomMap(map_id)){
            if(!LoadBroomMetadata(data_root,quest_census,player_start,player_start_yaw,state.broom)||
               !LoadChallengeMetadata(quest_census,player_start,player_start_yaw,state.challenge,descriptor->counts.challenge_scenes,
                   false,false,UsesRetailDispatcherDelays(map_id)))return reject("BROOM LESSON METADATA");
            for(const auto& a:state.character_draws)if(a.actor_reference==state.broom.lesson.player_reference){
                state.broom.start_head=a.base_origin;state.broom.start_head[1]+=kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters;
                state.broom.start_yaw=authored_pose::HeadingOfMesh(a.base_yaw);
            }
            state.challenge.collision_base=state.collision_triangles.size();
            for(const auto& door:state.doors){
                std::vector<GpuVertex> mesh(state.vertices.begin()+door.first_vertex,state.vertices.begin()+door.first_vertex+door.vertex_count);
                state.challenge.mover_triangles.push_back(door.tag=="cammover"?std::vector<CollisionTriangle>{}:BuildCollisionTriangles(mesh,door.vertex_count));
            }
            state.intro_cutscene.playing=false;
            RebuildChallengeCollision();
        }else if(IsRemChaseMap(map_id)){  // two CutScenes (Intro, Win)
            if(!LoadRemChaseRuntime(quest_census,player_start,player_start_yaw,state.remchase,state.broom)||
               !LoadChallengeMetadata(quest_census,player_start,player_start_yaw,state.challenge,descriptor->counts.challenge_scenes,
                   false,false,UsesRetailDispatcherDelays(map_id)))return reject("REMEMBRALL CHASE METADATA");
            for(const auto& a:state.character_draws)if(a.actor_reference==state.broom.lesson.player_reference){
                state.broom.start_head=a.base_origin;state.broom.start_head[1]+=kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters;
                state.broom.start_yaw=authored_pose::HeadingOfMesh(a.base_yaw);
            }
            state.challenge.collision_base=state.collision_triangles.size();
            state.intro_cutscene.playing=false;
            RebuildChallengeCollision();
        }else if(IsFlyKeysMap(map_id)){  // three CutScenes (Intro, Fail, Win), Exitdoors + CamMover
            if(!LoadFlyKeysRuntime(quest_census,player_start,player_start_yaw,state.flykeys,state.broom)||
               !LoadChallengeMetadata(quest_census,player_start,player_start_yaw,state.challenge,descriptor->counts.challenge_scenes))return reject("WINGED KEYS METADATA");  // row 26 counts
            for(const auto& a:state.character_draws)if(a.actor_reference==state.broom.lesson.player_reference){
                state.broom.start_head=a.base_origin;state.broom.start_head[1]+=kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters;
                state.broom.start_yaw=authored_pose::HeadingOfMesh(a.base_yaw);
            }
            state.challenge.collision_base=state.collision_triangles.size();
            for(const auto& door:state.doors){
                std::vector<GpuVertex> mesh(state.vertices.begin()+door.first_vertex,state.vertices.begin()+door.first_vertex+door.vertex_count);
                state.challenge.mover_triangles.push_back(door.tag=="cammover"?std::vector<CollisionTriangle>{}:BuildCollisionTriangles(mesh,door.vertex_count));
            }
            state.intro_cutscene.playing=false;
            RebuildChallengeCollision();
        }else if(map_id==0){
        // Authored audio events beside the scripted story
        if(!state.initial_audio_graph.Load(quest_census))HPVR_LOGE("[hpvr.quest.map0.audio] graph=REJECTED");
        state.audio_graph=state.initial_audio_graph;
        for(const auto& trigger:state.script_triggers)
            if(const auto* node=state.audio_graph.Find(trigger.actor_reference);node&&node->touch_enabled&&node->class_name=="engine.trigger")
                state.audio_zones.push_back(trigger);
        for(const auto& actor:quest_census.actors){
            if(actor.actor_reference==1858)state.peeves_trigger=ActorLocalPosition(actor,player_start,player_start_yaw);
            if(actor.actor_reference==861)state.peeves_home=ActorLocalPosition(actor,player_start,player_start_yaw);
            if(actor.actor_reference==1101)state.peeves_retreat=ActorLocalPosition(actor,player_start,player_start_yaw);
        }
        // tut1peeves0, HPath_A1/A3, HPath_B1, Trigger24 and Trigger26 of Lev_Tut1
        const auto peeves_at=[&](std::int32_t ref){
            const auto a=std::ranges::find(quest_census.actors,ref,&wand::Hp1ActorVisual::actor_reference);
            return a==quest_census.actors.end()?std::array<float,3>{}:ActorLocalPosition(*a,player_start,player_start_yaw);
        };
        state.tut1_peeves_route={peeves_at(2968),state.peeves_home,state.peeves_retreat,peeves_at(1203),{peeves_at(866),peeves_at(886)},peeves_at(1907),peeves_at(1908)};
        if(!LoadIntroCutscene(quest_census,player_start,player_start_yaw,&state.ron_intro,"cutscene51"))return reject("INTRO CUTSCENE");
        if(!LoadIntroCutscene(quest_census,player_start,player_start_yaw,&state.ron_lead,"cutscene0"))return reject("INTRO CUTSCENE");
        MakeRonLead(state.ron_lead);
        if(!LoadIntroCutscene(quest_census,player_start,player_start_yaw,&state.twins_transfer,"cutscene6")||
           !LoadIntroCutscene(quest_census,player_start,player_start_yaw,&state.peeves_departure,"cutscene5"))return reject("INTRO CUTSCENE");
        PrepareTwinsTransfer(state.twins_transfer);
        // baseChar loops IdleAnimName (and CutIdleAnim falls back to it): Filch sweeps, Ron and Dumbledore look about.
        for(auto& actor:state.character_draws)if(const auto a=std::ranges::find(quest_census.actors,actor.actor_reference,&wand::Hp1ActorVisual::actor_reference);
            a!=quest_census.actors.end()&&!actor.player)
            if(const auto idle=SerializedName(*a,"idleanimname");idle!="breathe"&&actor.clips.contains(idle)){
                const auto cut=SerializedName(*a,"cutidleanim");actor.authored_idle=idle;actor.idles_in_scenes=cut.empty()||cut==idle;}
        PreparePeevesDeparture(state.peeves_departure);
        state.twins_plot=TwinsPlotTouch(quest_census,player_start,player_start_yaw);
        if(!LoadIntroCutscene(quest_census,player_start,player_start_yaw,&state.twins_intro,"cutscene52") ||
           !LoadIntroCutscene(quest_census,player_start,player_start_yaw,&state.next_room,"cutscene54")||
           !LoadIntroCutscene(quest_census,player_start,player_start_yaw,&state.jump_finish,"cutscene55"))return reject("INTRO CUTSCENE");
        for(unsigned i=0;i<4;++i){
            constexpr std::array<const char*,4> names{"cutscene56","cutscene1","cutscene58","cutscene59"};
            if(!LoadIntroCutscene(quest_census,player_start,player_start_yaw,&state.story_encounters[i],names[i]))return reject("INTRO CUTSCENE");
        }
        state.intro_cutscene.playing=false;
        if(!LoadIntroCutscene(quest_census,player_start,player_start_yaw,&state.card_scene,"cutscene3")||
           !LoadIntroCutscene(quest_census,player_start,player_start_yaw,&state.lesson_exit,"cutscene60"))return reject("INTRO CUTSCENE");
        std::erase_if(state.card_scene.tracks,[](const auto& t){return t.cast_slot>=5;});
        for(auto& t:state.card_scene.tracks)for(auto& command:t.commands){
            if(AsciiFold(command)=="teleport swaplocfred")command="MoveTo NewFredLoc";
            if(AsciiFold(command)=="teleport swaplocgeorge")command="MoveTo NewGeorgeLoc";
        }
        }
        if(map_id!=0&&!state.challenge.scenes.empty()){  // last: the rows above keep what they bound
            for(auto& a:state.character_draws)a.classmate=classmates::ScriptForClass(AsciiFold(a.class_name));
            const auto cast=BindCutsceneCast(state.challenge,quest_census,state.character_draws,state.harry_actor);
            for(const auto& [ref,scene]:state.challenge.scenes)for(const auto& t:scene.tracks)
                if(const auto a=std::ranges::find(quest_census.actors,t.actor_reference,&wand::Hp1ActorVisual::actor_reference);!t.camera&&a!=quest_census.actors.end())
                    if(auto table=emotes::CollectEmotes(*a);!table.empty())state.cutscene_emotes[t.actor_reference]=std::move(table);
            if(map_id==fire2::kMapId)for(auto& zone:state.challenge.spatial)if(zone.event=="firstgate"&&!zone.spell&&!zone.checkpoint)
                zone.captured_walk=true;  // captured Harry opens Hagrid's gate (Trigger10 -> Mover8)
            if(map_id==kHogwartsGroundsMapId)for(auto& zone:state.challenge.spatial)if(zone.event=="closedoor"&&!zone.spell&&!zone.checkpoint)
                zone.captured_walk=true;  // the castle door shuts behind Harry during CutScene0 (Trigger8 -> Mover39)
            if(CooksActorMeshSwaps(map_id)){
                if(!state.mesh_variants.table.Load(quest_census))return false;
                state.mesh_variants.plan=mesh_variants::Plan(state.mesh_variants.table,mesh_variants::FiredTags(quest_census));
            }
            HPVR_LOGI("[hpvr.quest.cutscene.cast] map=%u tracks=%u speeds=%u walks=%u talks=%u talk_starts=%u talk_ends=%u",
                map_id,cast.tracks,cast.speeds,cast.walks,cast.talks,cast.starts,cast.ends);
        }
        state.texture_rgba8 = std::move(loaded_textures);
        state.texture_width = scene.texture_layer_width;
        state.texture_height = scene.texture_layer_height;
        state.texture_layers = loaded_texture_layers;
        state.fire_texture_layer = loaded_fire_texture_layer;
        state.lightmap_rgba8 = std::move(scene.lightmap_rgba8);
        state.lightmap_width = scene.lightmap_width;
        state.lightmap_height = scene.lightmap_height;
        state.decoded_lightmaps = scene.decoded_lightmap_count;
        state.decoded_textures = scene.decoded_texture_count;
        state.fallback_materials = scene.fallback_material_count;
        state.player_start_yaw = player_start_yaw;
        HPVR_LOGI(
            "[hpvr.quest.scene.data] status=READY vertices=%zu triangles=%zu "
            "textures=%zu fallback_materials=%zu layers=%u size=%ux%u "
            "rgba_bytes=%zu lightmaps=%zu lightmap_size=%ux%u "
            "lightmap_bytes=%zu player_start=%s yaw=%.6f scale=%.5f "
            "map_vertices=%u fixtures=%zu fixture_vertices=%u flames=%zu "
            "glows=%zu "
            "characters=%zu animation_frames=%u "
            "character_frame_vertices=%u collision_triangles=%zu "
            "capsule_radius_m=%.3f capsule_half_height_m=%.3f "
            "script_actors=%zu event_edges=%zu triggers=%zu lights=%zu "
            "audio_configured=%s cutscene=CutScene4 cutscene_tracks=%zu "
            "cutscene_locations=%zu dialogue_clips=%zu",
            state.vertices.size(), state.vertices.size() / 3,
            state.decoded_textures, state.fallback_materials,
            state.texture_layers, state.texture_width, state.texture_height,
            state.texture_rgba8.size(), state.decoded_lightmaps,
            state.lightmap_width, state.lightmap_height,
            state.lightmap_rgba8.size(), player_start.object_name,
            state.player_start_yaw, kMetersPerUnrealUnit,
            state.map_vertex_count, state.fixture_actor_count,
            state.fixture_vertex_count, state.flames.size(),
            state.glows.size(),
            state.character_draws.size(),
            state.animation_frame_count,
            state.character_frame_vertex_count,
            state.collision_triangles.size(),
            kPlayerCapsuleRadiusMeters,
            kPlayerCapsuleHalfHeightMeters,
            state.script_actor_count, state.script_event_edge_count,
            state.script_triggers.size(), state.authored_light_count,
            state.audio.IsConfigured() ? "YES" : "NO",
            state.intro_cutscene.tracks.size(),
            state.intro_cutscene.locations.size(),
            state.audio.DialogueClipCount());
        const auto read_stats=package_reads.stats();
        if(state.audio.DialogueClipCount()!=ExpectedSceneAudioClipCount(state.frontend.assets)){
            const auto detail="AUDIO CLIP COUNT expected="+std::to_string(ExpectedSceneAudioClipCount(state.frontend.assets))+
                " actual="+std::to_string(state.audio.DialogueClipCount());
            load_trace.Stage("AUDIO_LAYOUT_REJECTED");
            HPVR_LOGE("[hpvr.quest.scene.data] %s",detail.c_str());
            return reject(detail.c_str());
        }
        // Maps whose movers never rebuild the collision (map 0) are indexed here. With the switch off too: indexed later,
        // a parked prop (SyncPropCollision) would stay in the wrong cell after it is put back.
        if(!state.collision_grid.TailKnown(state.collision_triangles.size()))IndexSceneCollision(state,false);
        // Culling bounds over every baked frame (vertex space), built
        // last so later loaders (charms props, Lumos flags, creature draws) are included.
        state.culling={};state.mirror_culling={};
        state.static_world.world={};
        const bool static_path=HPVR_PERF_SWITCH("static",1)!=0;
        const bool old_culling=perf::RendererCullsRow(map_id,HPVR_PERF_SWITCH("questdraw",perf::kQuestDrawReductions)!=0)||HPVR_PERF_SWITCH("cullall",0);
        std::vector<std::pair<unsigned,unsigned>> mirror_ranges;
        for(const auto& mirror:state.mirrors)mirror_ranges.insert(mirror_ranges.end(),mirror.ranges.begin(),mirror.ranges.end());
        if(static_path||kPerfSwitchesLive){
            const auto begin=std::chrono::steady_clock::now();
            static_world::Options options;options.cell_order=old_culling;
            const auto patched=StaticWorldVertices(state.vertices,state.map_vertex_count);
            auto& w=state.static_world.world;
            w=static_world::Build(std::span<const GpuVertex>(patched),std::span<const std::pair<unsigned,unsigned>>(mirror_ranges),options);
            HPVR_LOGI("[hpvr.quest.world.static] status=BUILT map=%u triangles=%zu vertices=%zu of %u indices=%zu clusters=%zu/%zu/%zu/%zu "
                "ordered=%u ordered_wood=%zu sky=%u two_sided=%zu ms=%lld",map_id,w.source_triangles,w.vertices.size(),state.map_vertex_count,w.indices.size(),
                w.clusters[static_world::kPlain].size(),w.clusters[static_world::kMasked].size(),w.clusters[static_world::kSpecial].size(),
                w.clusters[static_world::kWood].size(),w.ordered.count/3,w.ordered_wood,w.sky.count/3,w.two_sided,
                static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-begin).count()));
        }
        if(old_culling||static_path||kPerfSwitchesLive||!state.mirrors.empty()){  // the captures of a mirror map need the spheres
            auto& c=state.culling;c.enabled=true;c.preview_row=old_culling;
            const auto add_span=[&](perf::Bounds& b,std::uint64_t first,std::uint64_t count){
                if(!count||first+count>state.vertices.size())return;
                for(auto i=first;i<first+count;++i)b.Add({state.vertices[i].position[0],state.vertices[i].position[1],state.vertices[i].position[2]});};
            if(old_culling&&(!static_path||kPerfSwitchesLive)){
                // Eye-relative sky (RestoreBroomSky, hogwarts.vert in_position+eye) goes into
                // never-culled clusters: its cooked position is sky-local, not where it shows.
                static_assert(perf::kEyeRelativeSkyFlag==kBroomSkyFlag,"perf sky flag must match the cook and hogwarts.vert");
                auto clusters=perf::BuildWorldClusters(std::span<const GpuVertex>(state.vertices),state.map_vertex_count,mirror_ranges);
                c.world=std::move(clusters.chunks);c.world_indices=std::move(clusters.indices);
                // Self-test of the picture comparison: one missing cluster must be noticed (picdiff.py --break).
                // Its triangles collapse to a point; without its chunk alone a merged draw could still cover them.
                if(const int drop=HPVR_PERF_SWITCH("dropcluster",-1);drop>=0&&std::size_t(drop)<c.world.size()){
                    const auto& gone=c.world[std::size_t(drop)];
                    for(std::uint32_t i=1;i<gone.count;++i)c.world_indices[gone.first+i]=c.world_indices[gone.first];
                    HPVR_LOGI("[hpvr.bench.dropcluster] status=DROPPED index=%d of=%zu vertices=%u",drop,c.world.size(),gone.count);
                }
            }
            for(const auto& d:state.character_draws){
                perf::Bounds b;
                for(const auto& [name,clip]:d.clips){
                    perf::Bounds own;add_span(own,clip.first_vertex,std::uint64_t(clip.frame_count)*d.vertex_count);b.Merge(own);
                    // Clips that share their first frame share the larger sphere.
                    if(auto& sphere=c.clips[clip.first_vertex];perf::SphereOf(own).radius>sphere.radius)sphere=perf::SphereOf(own);
                }
                c.characters.push_back(perf::SphereOf(b));
            }
            for(const auto& d:state.doors){perf::Bounds b;add_span(b,d.first_vertex,d.vertex_count);c.doors.push_back(perf::SphereOf(b));}
            for(const auto& p:state.challenge.props){
                // Every frame block ChallengePropDrawRange can pick: base, animation, settled, broken.
                perf::Bounds b;add_span(b,p.first,p.count);
                if(p.animation_frames)add_span(b,p.animation_first,std::uint64_t(p.animation_frames)*p.count);
                if(p.settled_frames)add_span(b,p.settled_first,std::uint64_t(p.settled_frames)*p.count);
                add_span(b,p.broken_first,p.broken_count);
                if(const auto head=KnightHeadRange(state.knight_heads,p.reference);head.second)add_span(b,head.first,head.second);
                c.props.push_back(perf::SphereOf(b));
            }
            for(const auto& f:state.flames){c.flame_positions.push_back(f.position);c.flame_scales.push_back(f.scale);}
            for(const auto& bean:state.beans){perf::Bounds b;add_span(b,bean.first,std::uint64_t(bean.count)*bean.frames);c.beans.push_back(perf::SphereOf(b));}
            state.mirror_culling=BuildMirrorCulling(state.mirrors,state.vertices,state.map_vertex_count);
            HPVR_LOGI("[hpvr.quest.perf] culling=%s world_chunks=%zu sky_chunks=%zu characters=%zu movers=%zu props=%zu pickups=%zu",
                old_culling?"ON":"SPHERES",c.world.size(),static_cast<std::size_t>(std::ranges::count_if(c.world,[](const auto& chunk){return chunk.always;})),
                c.characters.size(),c.doors.size(),c.props.size(),c.beans.size());
        }
        if(!IsLoaded()){
            load_trace.Stage("CPU_LAYOUT_REJECTED");
            HPVR_LOGE("[hpvr.quest.scene.data] status=CPU_LAYOUT_REJECTED map=%u characters=%zu doors=%zu scenes=%zu vertices=%zu layers=%u",
                map_id,state.character_draws.size(),state.doors.size(),state.challenge.scenes.size(),state.vertices.size(),state.texture_layers);
#if HPVR_ENABLE_QUIDDITCH_RUNTIME
            if(HasQuidditchMatch(map_id))  // desk bench diagnosis: which Quidditch check failed
                HPVR_LOGE("[hpvr.quest.scene.data] quidditch match=%d graph_healthy=%d scenes=%zu expected_scenes=%zu",
                    state.quidditch.match!=nullptr?1:0,state.challenge.graph.healthy()?1:0,state.challenge.scenes.size(),
                    static_cast<std::size_t>(quidditch::QuidditchCutsceneCount(map_id)));
#endif
            {   // desk bench diagnosis: the generic IsLoaded conditions, one flag each
                std::uint64_t expected=static_cast<std::uint64_t>(state.map_vertex_count)+state.fixture_vertex_count;
                bool doors_ok=true;
                for(const auto& door:state.doors){if(door.first_vertex!=expected){doors_ok=false;break;}expected+=door.vertex_count;}
                const auto aux=state.AuxiliaryVertexCount();  // same terms as IsLoaded
                const bool layout_ok=doors_ok&&aux<=state.vertices.size()&&
                    ValidateRuntimeVertexLayout(state.character_draws,state.beans,state.mirrors,expected,state.vertices.size()-aux);
                HPVR_LOGE("[hpvr.quest.scene.data] checks doors=%d layout=%d tex=%d map_v=%d fixture_v=%d fire_layer=%d char_v=%d anim=%d "
                    "collision=%d wand=%d triggers=%d script_actors=%d lights=%d intro=%d audio_count=%d audio_cfg=%d targets=%zu/%zu",
                    doors_ok?1:0,layout_ok?1:0,state.texture_rgba8.empty()?0:1,state.map_vertex_count>0?1:0,
                    state.fixture_vertex_count>0?1:0,state.fire_texture_layer<state.texture_layers?1:0,
                    state.character_frame_vertex_count>0?1:0,state.animation_frame_count==kCharacterAnimationFrameCount?1:0,
                    state.collision_triangles.empty()?0:1,state.wand_vertices.empty()?0:1,state.script_triggers.empty()?0:1,
                    state.script_actor_count>0?1:0,state.authored_light_count>0?1:0,state.intro_cutscene.available?1:0,
                    state.audio.DialogueClipCount()==ExpectedSceneAudioClipCount(state.frontend.assets)?1:0,
                    state.audio.IsConfigured()?1:0,state.spell_targets.TargetCount(),state.character_draws.size());
            }
            return false;
        }
        state.BuildMeshes();
        load_trace.Ready();
        HPVR_LOGI("[hpvr.quest.scene.cache] map=%u reads=%zu hits=%zu released_bytes=%zu",map_id,
            read_stats.reads,read_stats.hits,read_stats.retained_bytes);
        return true;
    } catch (const std::exception& error) {
        HPVR_LOGE("[hpvr.quest.scene.data] status=EXCEPTION error=%s",
                  error.what());
        SceneLoadTrace::Note(save_root,map_id,error.what());
    } catch (...) {
        HPVR_LOGE("[hpvr.quest.scene.data] status=UNKNOWN_EXCEPTION");
        SceneLoadTrace::Note(save_root,map_id,"UNKNOWN EXCEPTION");
    }
    return false;
}

bool QuestScene::CreateGpu(const VkPhysicalDevice physical_device,
                           const VkDevice device,
                           const VkQueue queue,
                           const std::uint32_t queue_family,
                           const VkRenderPass render_pass,unsigned width,unsigned height,unsigned mirror_width,unsigned mirror_height,
                           VkFormat color_format,VkFormat depth_format,unsigned frame_count) {
    State& state = *state_;
    if (!IsLoaded()) {
        HPVR_LOGE("[hpvr.quest.scene.gpu] status=UNLOADED_SCENE_REJECTED");
        return false;
    }
    if (IsGpuReady()) {
        return true;
    }
    state.physical_device = physical_device;
    state.device = device;
    state.queue = queue;
    state.queue_family = queue_family;
    const auto gpu_stage=[&](const char* name){SceneLoadTrace::Append(state.frontend.saves,state.map_id,name);};
    if(!state.reflections.Create(physical_device,device,queue,queue_family,width,height,color_format,depth_format)){DestroyGpu();return false;}
    if(!state.mirror_target.Create(physical_device,device,!state.mirrors.empty()?mirror_width:1,!state.mirrors.empty()?mirror_height:1,color_format,depth_format,static_cast<unsigned>(state.mirrors.size()))){DestroyGpu();return false;}
    gpu_stage("GPU_REFLECTION_RESOURCES_READY");

    VkPhysicalDeviceProperties device_properties{};
    vkGetPhysicalDeviceProperties(physical_device, &device_properties);
    const auto uniform_alignment = std::max<VkDeviceSize>(1, device_properties.limits.minUniformBufferOffsetAlignment);
    const auto uniform_stride = (sizeof(AbyssFogUniform) + uniform_alignment - 1) / uniform_alignment * uniform_alignment;
    if (!frame_count || frame_count > 32 || uniform_stride * (frame_count * 2U + 1U) > UINT32_MAX ||
        sizeof(AbyssFogUniform) > device_properties.limits.maxUniformBufferRange) { DestroyGpu(); return false; }
    state.abyss_uniform_stride = static_cast<std::uint32_t>(uniform_stride);
    state.abyss_frame_slots = frame_count * 2U;
    state.abyss_disabled_offset = state.abyss_uniform_stride * state.abyss_frame_slots;
    const auto uniform_bytes = uniform_stride * (state.abyss_frame_slots + 1U);
    if (!CreateBuffer(physical_device, device, uniform_bytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &state.abyss_uniform_buffer, &state.abyss_uniform_memory) ||
        !CheckVk(vkMapMemory(device, state.abyss_uniform_memory, 0, uniform_bytes, 0,
                            &state.abyss_uniform_mapped), "vkMapMemory(abyss uniforms)")) { DestroyGpu(); return false; }
    std::memset(state.abyss_uniform_mapped, 0, static_cast<std::size_t>(uniform_bytes));
    VkFormatProperties texture_format_properties{};
    vkGetPhysicalDeviceFormatProperties(physical_device,
                                        VK_FORMAT_R8G8B8A8_SRGB,
                                        &texture_format_properties);
    constexpr VkFormatFeatureFlags kRequiredTextureFeatures =
        VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
        VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    if (state.texture_width >
            device_properties.limits.maxImageDimension2D ||
        state.texture_height >
            device_properties.limits.maxImageDimension2D ||
        state.lightmap_width >
            device_properties.limits.maxImageDimension2D ||
        state.lightmap_height >
            device_properties.limits.maxImageDimension2D ||
        state.texture_layers > device_properties.limits.maxImageArrayLayers ||
        (texture_format_properties.optimalTilingFeatures &
         kRequiredTextureFeatures) != kRequiredTextureFeatures) {
        HPVR_LOGE(
            "[hpvr.quest.scene.vk] status=TEXTURE_CAPABILITY_REJECTED "
            "size=%ux%u layers=%u max_dimension=%u max_layers=%u "
            "features=0x%x",
            state.texture_width, state.texture_height, state.texture_layers,
            device_properties.limits.maxImageDimension2D,
            device_properties.limits.maxImageArrayLayers,
            texture_format_properties.optimalTilingFeatures);
        DestroyGpu();
        return false;
    }

    const VkDeviceSize vertex_bytes =
        VkDeviceSize(state.meshes.compact ? state.meshes.kept_vertices : state.vertices.size()) * sizeof(GpuVertex);
    if (!CreateBuffer(physical_device, device, vertex_bytes,
                      VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                          VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      &state.vertex_buffer, &state.vertex_memory)) {
        DestroyGpu();
        return false;
    }
    void* mapped_vertices = nullptr;
    if (!CheckVk(vkMapMemory(device, state.vertex_memory, 0, vertex_bytes, 0,
                             &mapped_vertices),
                 "vkMapMemory(vertices)")) {
        DestroyGpu();
        return false;
    }
    if (!state.meshes.compact)
        std::memcpy(mapped_vertices, state.vertices.data(),
                    static_cast<std::size_t>(vertex_bytes));
    // Blended faces leave the opaque draws; blended sky sheets need the prepass-only sky.
    if (!CreateSurfacePass(physical_device, device, state.vertices, state.map_vertex_count, state.doors, &state.surface_pass) ||
        !CreateDynamicLightTiles(physical_device, device, &state.dynamic_light)) {
        DestroyGpu();
        return false;
    }
    if (state.meshes.compact)
        CopyKeptVertices(state.vertices, state.map_vertex_count, state.meshes, state.surface_pass.pass.sky.count != 0U, static_cast<GpuVertex*>(mapped_vertices));
    else
        PatchSurfaceVertices(state.vertices, state.map_vertex_count, state.doors, state.surface_pass.pass.sky.count != 0U,
                             static_cast<GpuVertex*>(mapped_vertices));
    vkUnmapMemory(device, state.vertex_memory);
    gpu_stage("GPU_SCENE_VERTICES_READY");
    if(!CreateStaticWorldBuffers(physical_device,device,queue,queue_family,&state.static_world)){DestroyGpu();return false;}
    if(!state.culling.world_indices.empty()){  // clustered world index buffer
        const VkDeviceSize bytes=state.culling.world_indices.size()*sizeof(std::uint32_t);
        void* mapped=nullptr;
        if(!CreateBuffer(physical_device,device,bytes,VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &state.culling.index_buffer,&state.culling.index_memory)||
            !CheckVk(vkMapMemory(device,state.culling.index_memory,0,bytes,0,&mapped),"vkMapMemory(world indices)")){
            DestroyGpu();return false;
        }
        std::memcpy(mapped,state.culling.world_indices.data(),static_cast<std::size_t>(bytes));
        vkUnmapMemory(device,state.culling.index_memory);
    }
    if(state.map_id==2||IsRemChaseMap(state.map_id)||IsFlyKeysMap(state.map_id)||!state.broom_avatar.vertices.empty()/*Quidditch*/){  // mounted avatar
        const auto bytes=state.broom_avatar.vertices.size()*sizeof(GpuVertex);
        void* mapped=nullptr;
        if(!bytes||!CreateBuffer(physical_device,device,bytes,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &state.broom_avatar_buffer,&state.broom_avatar_memory)||
            !CheckVk(vkMapMemory(device,state.broom_avatar_memory,0,bytes,0,&mapped),"vkMapMemory(broom avatar)")){
            DestroyGpu();return false;
        }
        std::memcpy(mapped,state.broom_avatar.vertices.data(),bytes);
        vkUnmapMemory(device,state.broom_avatar_memory);
    }
    if(const auto prepass=BuildSkyBackdropPrepass(state.vertices,state.map_vertex_count);prepass.backdrop_vertices){
        // UE1 draws the sky zone into PF_FakeBackdrop windows, which still hide what lies
        // behind them. The sky room is painted first without depth, then the windows write depth only.
        const auto bytes=prepass.vertices.size()*sizeof(GpuVertex);
        void* mapped=nullptr;
        if(!CreateBuffer(physical_device,device,bytes,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &state.sky_backdrop_buffer,&state.sky_backdrop_memory)||
            !CheckVk(vkMapMemory(device,state.sky_backdrop_memory,0,bytes,0,&mapped),"vkMapMemory(sky backdrop)")){
            DestroyGpu();return false;
        }
        std::memcpy(mapped,prepass.vertices.data(),bytes);
        PatchSurfaceVertices(prepass.vertices,prepass.sky_vertices,{},false,static_cast<GpuVertex*>(mapped));
        vkUnmapMemory(device,state.sky_backdrop_memory);
        state.sky_windows=SkyWindowsOf(prepass);
        state.sky_prepass_vertices=prepass.sky_vertices;state.backdrop_prepass_vertices=prepass.backdrop_vertices;
        HPVR_LOGI("[hpvr.quest.sky.backdrop] status=READY sky_vertices=%u backdrop_vertices=%u",
            prepass.sky_vertices,prepass.backdrop_vertices);
    }
    if(!state.UploadMeshes()){DestroyGpu();return false;}

    const VkDeviceSize wand_vertex_bytes =
        state.wand_vertices.size() * sizeof(WandGpuVertex);
    if (!CreateBuffer(physical_device, device, wand_vertex_bytes,
                      VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                          VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      &state.wand_vertex_buffer, &state.wand_vertex_memory)) {
        DestroyGpu();
        return false;
    }
    void* mapped_wand_vertices = nullptr;
    if (!CheckVk(vkMapMemory(device, state.wand_vertex_memory, 0,
                             wand_vertex_bytes, 0, &mapped_wand_vertices),
                 "vkMapMemory(wand vertices)")) {
        DestroyGpu();
        return false;
    }
    std::memcpy(mapped_wand_vertices, state.wand_vertices.data(),
                static_cast<std::size_t>(wand_vertex_bytes));
    vkUnmapMemory(device, state.wand_vertex_memory);

    const VkDeviceSize guide_vertex_bytes = sizeof(kGuideQuad);
    if (!CreateBuffer(physical_device, device, guide_vertex_bytes,
                      VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                          VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      &state.guide_vertex_buffer,
                      &state.guide_vertex_memory)) {
        DestroyGpu();
        return false;
    }
    void* mapped_guide_vertices = nullptr;
    if (!CheckVk(vkMapMemory(device, state.guide_vertex_memory, 0,
                             guide_vertex_bytes, 0, &mapped_guide_vertices),
                 "vkMapMemory(guide vertices)")) {
        DestroyGpu();
        return false;
    }
    std::memcpy(mapped_guide_vertices, kGuideQuad.data(),
                static_cast<std::size_t>(guide_vertex_bytes));
    vkUnmapMemory(device, state.guide_vertex_memory);

    const VkDeviceSize glow_vertex_bytes =
        state.glow_vertices.size() * sizeof(WandGpuVertex);
    if (!CreateBuffer(physical_device, device, glow_vertex_bytes,
                      VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                          VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      &state.glow_vertex_buffer,
                      &state.glow_vertex_memory)) {
        DestroyGpu();
        return false;
    }
    void* mapped_glow_vertices = nullptr;
    if (!CheckVk(vkMapMemory(device, state.glow_vertex_memory, 0,
                             glow_vertex_bytes, 0, &mapped_glow_vertices),
                 "vkMapMemory(radial glow vertices)")) {
        DestroyGpu();
        return false;
    }
    std::memcpy(mapped_glow_vertices, state.glow_vertices.data(),
                static_cast<std::size_t>(glow_vertex_bytes));
    vkUnmapMemory(device, state.glow_vertex_memory);

    std::size_t marker_vertex_count=state.target_marker.vertices.size();
    for(const auto& marker:state.charms_markers)marker_vertex_count+=marker.vertices.size();
    const VkDeviceSize particle_vertex_bytes = sizeof(kParticleQuad)+marker_vertex_count*sizeof(ParticleGpuVertex);
    if (!CreateBuffer(physical_device, device, particle_vertex_bytes,
                      VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                          VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      &state.particle_vertex_buffer,
                      &state.particle_vertex_memory)) {
        DestroyGpu();
        return false;
    }
    void* mapped_particle_vertices = nullptr;
    if (!CheckVk(vkMapMemory(device, state.particle_vertex_memory, 0,
                             particle_vertex_bytes, 0,
                             &mapped_particle_vertices),
                 "vkMapMemory(particle vertices)")) {
        DestroyGpu();
        return false;
    }
    std::memcpy(mapped_particle_vertices, kParticleQuad.data(),
                sizeof(kParticleQuad));
    auto* marker_vertices=static_cast<ParticleGpuVertex*>(mapped_particle_vertices)+kParticleQuad.size();
    for(std::size_t i=0;i<state.target_marker.vertices.size();++i){
        const auto& v=state.target_marker.vertices[i];
        marker_vertices[i]={{v.position[0],v.position[1],v.position[2]},{v.texture_uv[0],v.texture_uv[1]}};
    }
    marker_vertices+=state.target_marker.vertices.size();
    for(const auto& marker:state.charms_markers)for(const auto& v:marker.vertices)
        *marker_vertices++={{v.position[0],v.position[1],v.position[2]},{v.texture_uv[0],v.texture_uv[1]}};
    vkUnmapMemory(device, state.particle_vertex_memory);

    VkBuffer staging_buffer = VK_NULL_HANDLE;
    VkDeviceMemory staging_memory = VK_NULL_HANDLE;
    const VkDeviceSize texture_bytes = state.texture_rgba8.size();
    if (!CreateBuffer(physical_device, device, texture_bytes,
                      VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                          VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      &staging_buffer, &staging_memory)) {
        DestroyGpu();
        return false;
    }
    void* mapped_texture = nullptr;
    if (!CheckVk(vkMapMemory(device, staging_memory, 0, texture_bytes, 0,
                             &mapped_texture),
                 "vkMapMemory(texture)")) {
        vkDestroyBuffer(device, staging_buffer, nullptr);
        vkFreeMemory(device, staging_memory, nullptr);
        DestroyGpu();
        return false;
    }
    std::memcpy(mapped_texture, state.texture_rgba8.data(),
                static_cast<std::size_t>(texture_bytes));
    vkUnmapMemory(device, staging_memory);

    VkImageCreateInfo image_info{};
    image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image_info.imageType = VK_IMAGE_TYPE_2D;
    image_info.format = VK_FORMAT_R8G8B8A8_SRGB;
    image_info.extent = {state.texture_width, state.texture_height, 1};
    image_info.mipLevels = 1;
    image_info.arrayLayers = state.texture_layers;
    image_info.samples = VK_SAMPLE_COUNT_1_BIT;
    image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
    image_info.usage =
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (!CheckVk(vkCreateImage(device, &image_info, nullptr,
                               &state.texture_image),
                 "vkCreateImage(scene texture)")) {
        vkDestroyBuffer(device, staging_buffer, nullptr);
        vkFreeMemory(device, staging_memory, nullptr);
        DestroyGpu();
        return false;
    }
    VkMemoryRequirements image_requirements{};
    vkGetImageMemoryRequirements(device, state.texture_image,
                                 &image_requirements);
    std::uint32_t image_memory_type = 0;
    if (!FindMemoryType(physical_device, image_requirements.memoryTypeBits,
                        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                        &image_memory_type)) {
        HPVR_LOGE("[hpvr.quest.scene.vk] status=IMAGE_MEMORY_TYPE_MISSING");
        vkDestroyBuffer(device, staging_buffer, nullptr);
        vkFreeMemory(device, staging_memory, nullptr);
        DestroyGpu();
        return false;
    }
    VkMemoryAllocateInfo image_allocate{};
    image_allocate.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    image_allocate.allocationSize = image_requirements.size;
    image_allocate.memoryTypeIndex = image_memory_type;
    if (!CheckVk(vkAllocateMemory(device, &image_allocate, nullptr,
                                  &state.texture_memory),
                 "vkAllocateMemory(scene texture)") ||
        !CheckVk(vkBindImageMemory(device, state.texture_image,
                                   state.texture_memory, 0),
                 "vkBindImageMemory(scene texture)")) {
        vkDestroyBuffer(device, staging_buffer, nullptr);
        vkFreeMemory(device, staging_memory, nullptr);
        DestroyGpu();
        return false;
    }

    VkCommandPool upload_pool = VK_NULL_HANDLE;
    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pool_info.queueFamilyIndex = queue_family;
    VkCommandBuffer upload_command = VK_NULL_HANDLE;
    VkFence upload_fence = VK_NULL_HANDLE;
    bool upload_ok = CheckVk(vkCreateCommandPool(
                                 device, &pool_info, nullptr, &upload_pool),
                             "vkCreateCommandPool(scene upload)");
    if (upload_ok) {
        VkCommandBufferAllocateInfo command_allocate{};
        command_allocate.sType =
            VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        command_allocate.commandPool = upload_pool;
        command_allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        command_allocate.commandBufferCount = 1;
        upload_ok = CheckVk(vkAllocateCommandBuffers(
                                device, &command_allocate, &upload_command),
                            "vkAllocateCommandBuffers(scene upload)");
    }
    if (upload_ok) {
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        upload_ok = CheckVk(vkBeginCommandBuffer(upload_command, &begin),
                            "vkBeginCommandBuffer(scene upload)");
    }
    if (upload_ok) {
        VkImageMemoryBarrier to_transfer{};
        to_transfer.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        to_transfer.srcAccessMask = 0;
        to_transfer.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        to_transfer.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        to_transfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        to_transfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        to_transfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        to_transfer.image = state.texture_image;
        to_transfer.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        to_transfer.subresourceRange.levelCount = 1;
        to_transfer.subresourceRange.layerCount = state.texture_layers;
        vkCmdPipelineBarrier(upload_command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                             nullptr, 1, &to_transfer);

        VkBufferImageCopy copy{};
        copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        copy.imageSubresource.layerCount = state.texture_layers;
        copy.imageExtent = {state.texture_width, state.texture_height, 1};
        vkCmdCopyBufferToImage(upload_command, staging_buffer,
                               state.texture_image,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);

        VkImageMemoryBarrier to_sample{};
        to_sample.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        to_sample.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        to_sample.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        to_sample.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        to_sample.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        to_sample.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        to_sample.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        to_sample.image = state.texture_image;
        to_sample.subresourceRange = to_transfer.subresourceRange;
        vkCmdPipelineBarrier(upload_command, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0,
                             nullptr, 0, nullptr, 1, &to_sample);
        upload_ok = CheckVk(vkEndCommandBuffer(upload_command),
                            "vkEndCommandBuffer(scene upload)");
    }
    if (upload_ok) {
        VkFenceCreateInfo fence_info{};
        fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        upload_ok = CheckVk(vkCreateFence(device, &fence_info, nullptr,
                                          &upload_fence),
                            "vkCreateFence(scene upload)");
    }
    if (upload_ok) {
        VkSubmitInfo submit{};
        submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &upload_command;
        upload_ok = CheckVk(vkQueueSubmit(queue, 1, &submit, upload_fence),
                            "vkQueueSubmit(scene upload)") &&
                    CheckVk(vkWaitForFences(device, 1, &upload_fence, VK_TRUE,
                                            UINT64_MAX),
                            "vkWaitForFences(scene upload)");
    }
    if (upload_fence != VK_NULL_HANDLE) {
        vkDestroyFence(device, upload_fence, nullptr);
    }
    if (upload_pool != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device, upload_pool, nullptr);
    }
    vkDestroyBuffer(device, staging_buffer, nullptr);
    vkFreeMemory(device, staging_memory, nullptr);
    if (!upload_ok) {
        DestroyGpu();
        return false;
    }
    gpu_stage("GPU_TEXTURE_ARRAY_READY");

    VkImageViewCreateInfo image_view_info{};
    image_view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    image_view_info.image = state.texture_image;
    image_view_info.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    image_view_info.format = VK_FORMAT_R8G8B8A8_SRGB;
    image_view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    image_view_info.subresourceRange.levelCount = 1;
    image_view_info.subresourceRange.layerCount = state.texture_layers;
    if (!CheckVk(vkCreateImageView(device, &image_view_info, nullptr,
                                   &state.texture_view),
                 "vkCreateImageView(scene texture)")) {
        DestroyGpu();
        return false;
    }

    VkSamplerCreateInfo sampler_info{};
    sampler_info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampler_info.magFilter = VK_FILTER_LINEAR;
    sampler_info.minFilter = VK_FILTER_LINEAR;
    sampler_info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_info.maxLod = 0.0F;
    if (!CheckVk(vkCreateSampler(device, &sampler_info, nullptr,
                                 &state.sampler),
                 "vkCreateSampler(scene)")) {
        DestroyGpu();
        return false;
    }
    if (!CreateSampledTexture2D(
            physical_device, device, queue, queue_family,
            state.lightmap_rgba8, state.lightmap_width,
            state.lightmap_height, &state.lightmap_image,
            &state.lightmap_memory, &state.lightmap_view,
            &state.lightmap_sampler)) {
        HPVR_LOGE("[hpvr.quest.scene.vk] status=LIGHTMAP_UPLOAD_REJECTED");
        DestroyGpu();
        return false;
    }

    VkDescriptorSetLayoutBinding texture_binding{};
    texture_binding.binding = 0;
    texture_binding.descriptorType =
        VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    texture_binding.descriptorCount = 1;
    texture_binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutBinding lightmap_binding = texture_binding;
    lightmap_binding.binding = 1;
    auto reflection_color=texture_binding;reflection_color.binding=2;
    auto reflection_depth=texture_binding;reflection_depth.binding=3;
    auto reflection_uniform=texture_binding;reflection_uniform.binding=4;reflection_uniform.descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    auto abyss_uniform = reflection_uniform;
    abyss_uniform.binding = 5;
    abyss_uniform.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    auto mirror_texture=texture_binding;mirror_texture.binding=6;
    auto wood_texture=texture_binding;wood_texture.binding=7;
    const std::array descriptor_bindings{texture_binding, lightmap_binding,reflection_color,reflection_depth,reflection_uniform,abyss_uniform,mirror_texture,wood_texture};
    VkDescriptorSetLayoutCreateInfo set_layout_info{};
    set_layout_info.sType =
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    set_layout_info.bindingCount =
        static_cast<std::uint32_t>(descriptor_bindings.size());
    set_layout_info.pBindings = descriptor_bindings.data();
    if (!CheckVk(vkCreateDescriptorSetLayout(
                     device, &set_layout_info, nullptr,
                     &state.descriptor_set_layout),
                 "vkCreateDescriptorSetLayout(scene)")) {
        DestroyGpu();
        return false;
    }
    VkDescriptorPoolSize pool_size{};
    pool_size.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    pool_size.descriptorCount = 6;
    const std::array<VkDescriptorPoolSize,3> pool_sizes{{pool_size,{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1},{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,1}}};
    VkDescriptorPoolCreateInfo descriptor_pool_info{};
    descriptor_pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    descriptor_pool_info.maxSets = 1;
    descriptor_pool_info.poolSizeCount = pool_sizes.size();
    descriptor_pool_info.pPoolSizes = pool_sizes.data();
    if (!CheckVk(vkCreateDescriptorPool(device, &descriptor_pool_info, nullptr,
                                        &state.descriptor_pool),
                 "vkCreateDescriptorPool(scene)")) {
        DestroyGpu();
        return false;
    }
    VkDescriptorSetAllocateInfo set_allocate{};
    set_allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    set_allocate.descriptorPool = state.descriptor_pool;
    set_allocate.descriptorSetCount = 1;
    set_allocate.pSetLayouts = &state.descriptor_set_layout;
    if (!CheckVk(vkAllocateDescriptorSets(device, &set_allocate,
                                          &state.descriptor_set),
                 "vkAllocateDescriptorSets(scene)")) {
        DestroyGpu();
        return false;
    }
    VkDescriptorImageInfo descriptor_image{};
    descriptor_image.sampler = state.sampler;
    descriptor_image.imageView = state.texture_view;
    descriptor_image.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkDescriptorImageInfo lightmap_descriptor_image{};
    lightmap_descriptor_image.sampler = state.lightmap_sampler;
    lightmap_descriptor_image.imageView = state.lightmap_view;
    lightmap_descriptor_image.imageLayout =
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    std::array<VkWriteDescriptorSet, 2> descriptor_writes{};
    for (std::size_t index = 0; index < descriptor_writes.size(); ++index) {
        descriptor_writes[index].sType =
            VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptor_writes[index].dstSet = state.descriptor_set;
        descriptor_writes[index].dstBinding =
            static_cast<std::uint32_t>(index);
        descriptor_writes[index].descriptorCount = 1;
        descriptor_writes[index].descriptorType =
        VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    }
    descriptor_writes[0].pImageInfo = &descriptor_image;
    descriptor_writes[1].pImageInfo = &lightmap_descriptor_image;
    vkUpdateDescriptorSets(
        device, static_cast<std::uint32_t>(descriptor_writes.size()),
        descriptor_writes.data(), 0, nullptr);
    state.reflections.Bind(state.descriptor_set);
    state.mirror_target.Bind(state.descriptor_set);
    const VkDescriptorBufferInfo abyss_buffer_info{state.abyss_uniform_buffer, 0, sizeof(AbyssFogUniform)};
    VkWriteDescriptorSet abyss_write{};
    abyss_write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    abyss_write.dstSet = state.descriptor_set; abyss_write.dstBinding = 5; abyss_write.descriptorCount = 1;
    abyss_write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    abyss_write.pBufferInfo = &abyss_buffer_info;
    vkUpdateDescriptorSets(device, 1, &abyss_write, 0, nullptr);

    gpu_stage("GPU_LIGHTMAP_AND_DESCRIPTORS_READY");
    VkPushConstantRange push_range{};
    push_range.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    push_range.size = sizeof(float) * 16 + sizeof(AuthoredDarkLightPush);
    static_assert(sizeof(float) * 16 + sizeof(AuthoredDarkLightPush) == 128);
    VkPipelineLayoutCreateInfo pipeline_layout_info{};
    pipeline_layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipeline_layout_info.setLayoutCount = 1;
    pipeline_layout_info.pSetLayouts = &state.descriptor_set_layout;
    pipeline_layout_info.pushConstantRangeCount = 1;
    pipeline_layout_info.pPushConstantRanges = &push_range;
    if (!CheckVk(vkCreatePipelineLayout(device, &pipeline_layout_info, nullptr,
                                        &state.pipeline_layout),
                 "vkCreatePipelineLayout(scene)")) {
        DestroyGpu();
        return false;
    }

    const VkShaderModule vertex_shader = CreateShaderModule(
        device, kHogwartsVertexSpirv, kHogwartsVertexSpirvSize);
    const VkShaderModule fragment_shader = CreateShaderModule(
        device, kHogwartsFragmentSpirv, kHogwartsFragmentSpirvSize);
    if (vertex_shader == VK_NULL_HANDLE || fragment_shader == VK_NULL_HANDLE) {
        if (fragment_shader != VK_NULL_HANDLE) {
            vkDestroyShaderModule(device, fragment_shader, nullptr);
        }
        if (vertex_shader != VK_NULL_HANDLE) {
            vkDestroyShaderModule(device, vertex_shader, nullptr);
        }
        DestroyGpu();
        return false;
    }
    VkPipelineShaderStageCreateInfo shader_stages[2]{};
    shader_stages[0].sType =
        VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    shader_stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    shader_stages[0].module = vertex_shader;
    shader_stages[0].pName = "main";
    shader_stages[1].sType =
        VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    shader_stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    shader_stages[1].module = fragment_shader;
    shader_stages[1].pName = "main";

    VkVertexInputBindingDescription vertex_binding{};
    vertex_binding.binding = 0;
    vertex_binding.stride = sizeof(GpuVertex);
    vertex_binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    VkVertexInputAttributeDescription attributes[7]{};
    attributes[0] = {0, 0, VK_FORMAT_R32G32B32_SFLOAT,
                     static_cast<std::uint32_t>(offsetof(GpuVertex, position))};
    attributes[1] = {1, 0, VK_FORMAT_R32G32_SFLOAT,
                     static_cast<std::uint32_t>(offsetof(GpuVertex, texture_uv))};
    attributes[2] = {2, 0, VK_FORMAT_R32_UINT,
                     static_cast<std::uint32_t>(
                         offsetof(GpuVertex, texture_layer))};
    attributes[3] = {3, 0, VK_FORMAT_R32_UINT,
                     static_cast<std::uint32_t>(
                         offsetof(GpuVertex, polygon_flags))};
    attributes[4] = {4, 0, VK_FORMAT_R32_UINT,
                     static_cast<std::uint32_t>(
                         offsetof(GpuVertex, packed_light))};
    attributes[5] = {5, 0, VK_FORMAT_R32G32_SFLOAT,
                     static_cast<std::uint32_t>(
                         offsetof(GpuVertex, lightmap_uv))};
    attributes[6] = {6, 0, VK_FORMAT_R32_UINT,
                     static_cast<std::uint32_t>(
                         offsetof(GpuVertex, has_lightmap))};
    VkPipelineVertexInputStateCreateInfo vertex_input{};
    vertex_input.sType =
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertex_input.vertexBindingDescriptionCount = 1;
    vertex_input.pVertexBindingDescriptions = &vertex_binding;
    vertex_input.vertexAttributeDescriptionCount = 7;
    vertex_input.pVertexAttributeDescriptions = attributes;
    VkPipelineInputAssemblyStateCreateInfo assembly{};
    assembly.sType =
        VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport_state{};
    viewport_state.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport_state.viewportCount = 1;
    viewport_state.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rasterization{};
    rasterization.sType =
        VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterization.polygonMode = VK_POLYGON_MODE_FILL;
    rasterization.cullMode = VK_CULL_MODE_NONE;
    rasterization.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterization.lineWidth = 1.0F;
    VkPipelineMultisampleStateCreateInfo multisample{};
    multisample.sType =
        VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depth{};
    depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depth.depthTestEnable = VK_TRUE;
    depth.depthWriteEnable = VK_TRUE;
    depth.depthCompareOp = VK_COMPARE_OP_LESS;
    VkPipelineColorBlendAttachmentState blend_attachment{};
    blend_attachment.colorWriteMask =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
        VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo blend{};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = 1;
    blend.pAttachments = &blend_attachment;
    constexpr VkDynamicState dynamic_states[]{VK_DYNAMIC_STATE_VIEWPORT,
                                               VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = dynamic_states;
    VkGraphicsPipelineCreateInfo pipeline_info{};
    pipeline_info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipeline_info.stageCount = 2;
    pipeline_info.pStages = shader_stages;
    pipeline_info.pVertexInputState = &vertex_input;
    pipeline_info.pInputAssemblyState = &assembly;
    pipeline_info.pViewportState = &viewport_state;
    pipeline_info.pRasterizationState = &rasterization;
    pipeline_info.pMultisampleState = &multisample;
    pipeline_info.pDepthStencilState = &depth;
    pipeline_info.pColorBlendState = &blend;
    pipeline_info.pDynamicState = &dynamic;
    pipeline_info.layout = state.pipeline_layout;
    pipeline_info.renderPass = render_pass;
    const bool pipeline_ok = CheckVk(
        vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipeline_info,
                                  nullptr, &state.pipeline),
        "vkCreateGraphicsPipelines(scene)");
    const bool wood_ok=pipeline_ok&&CreateWoodPass(physical_device,device,state.descriptor_set_layout,state.descriptor_set,state.vertices,
        state.map_vertex_count,color_format,depth_format,pipeline_info,&state.wood);
    // Authored one-sided brushes must not show their embedded back faces
    // against the arch. Real PF_TwoSided movers keep the normal no-cull path.
    rasterization.cullMode=VK_CULL_MODE_BACK_BIT;
    const bool mover_ok=CheckVk(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&pipeline_info,nullptr,&state.mover_pipeline),"vkCreateGraphicsPipelines(mover_sidedness)")&&
        CreateStaticWorldPipelines(device,pipeline_info,state.map_id==1,&state.static_world);
    rasterization.cullMode=VK_CULL_MODE_NONE;
    bool mirror_ok=true;
    if(HasCastleRewards(state.map_id)){
        auto mirror_push=push_range;mirror_push.stageFlags=VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT;
        auto mirror_layout_info=pipeline_layout_info;mirror_layout_info.pPushConstantRanges=&mirror_push;
        mirror_ok=vkCreatePipelineLayout(device,&mirror_layout_info,nullptr,&state.mirror_layout)==VK_SUCCESS;
        const auto mv=CreateShaderModule(device,kMirrorVertexSpirv,kMirrorVertexSpirvSize);
        const auto mf=CreateShaderModule(device,kMirrorFragmentSpirv,kMirrorFragmentSpirvSize);
        const auto mc=CreateShaderModule(device,kMirrorCaptureFragmentSpirv,kMirrorCaptureFragmentSpirvSize);
        const auto veil=CreateShaderModule(device,kMirrorVeilFragmentSpirv,kMirrorVeilFragmentSpirvSize);
        if(mirror_ok&&mv&&mf&&mc&&veil){
            auto mirror_info=pipeline_info;
            std::array<VkPipelineShaderStageCreateInfo,2> stages{shader_stages[0],shader_stages[1]};
            stages[0].module=mv;stages[1].module=mc;mirror_info.pStages=stages.data();mirror_info.layout=state.mirror_layout;
            mirror_info.renderPass=state.mirror_target.Pass();
            mirror_ok=vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&mirror_info,nullptr,&state.mirror_capture_pipeline)==VK_SUCCESS;
            mirror_ok=CreateMeshMirrorPipeline(device,mirror_info,&state.meshes)&&mirror_ok;
            {   // The reflection flips the winding, so the faces turned to the glass are the back ones.
                auto blend_depth=depth;blend_depth.depthWriteEnable=VK_FALSE;mirror_info.pDepthStencilState=&blend_depth;
                auto blend_raster=rasterization;blend_raster.cullMode=VK_CULL_MODE_FRONT_BIT;mirror_info.pRasterizationState=&blend_raster;
                auto light=blend_attachment;light.blendEnable=VK_TRUE;light.colorBlendOp=light.alphaBlendOp=VK_BLEND_OP_ADD;
                light.srcColorBlendFactor=VK_BLEND_FACTOR_ONE;light.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                light.srcAlphaBlendFactor=VK_BLEND_FACTOR_ZERO;light.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE;
                auto light_blend=blend;light_blend.pAttachments=&light;mirror_info.pColorBlendState=&light_blend;
                mirror_ok=(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&mirror_info,nullptr,&state.mirror_capture_blend)==VK_SUCCESS)&&mirror_ok;
                mirror_info.pDepthStencilState=pipeline_info.pDepthStencilState;mirror_info.pRasterizationState=pipeline_info.pRasterizationState;
                mirror_info.pColorBlendState=pipeline_info.pColorBlendState;
            }
            mirror_info.renderPass=render_pass;
            stages[1].module=mf;
            auto composite_depth=depth;composite_depth.depthCompareOp=VK_COMPARE_OP_LESS_OR_EQUAL;mirror_info.pDepthStencilState=&composite_depth;
            mirror_ok=(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&mirror_info,nullptr,&state.mirror_composite_pipeline)==VK_SUCCESS)&&mirror_ok;
            composite_depth.depthWriteEnable=VK_FALSE;
            auto veil_attachment=blend_attachment;veil_attachment.blendEnable=VK_TRUE;
            veil_attachment.srcColorBlendFactor=VK_BLEND_FACTOR_SRC_ALPHA;
            veil_attachment.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            veil_attachment.colorBlendOp=VK_BLEND_OP_ADD;
            veil_attachment.srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE;
            veil_attachment.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            veil_attachment.alphaBlendOp=VK_BLEND_OP_ADD;
            auto veil_blend=blend;veil_blend.pAttachments=&veil_attachment;mirror_info.pColorBlendState=&veil_blend;
            stages[1].module=veil;
            mirror_ok=(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&mirror_info,nullptr,&state.mirror_veil_pipeline)==VK_SUCCESS)&&mirror_ok;
        }else mirror_ok=false;
        if(mv)vkDestroyShaderModule(device,mv,nullptr);if(mf)vkDestroyShaderModule(device,mf,nullptr);
        if(mc)vkDestroyShaderModule(device,mc,nullptr);
        if(veil)vkDestroyShaderModule(device,veil,nullptr);
    }
    depth.depthTestEnable=VK_FALSE;depth.depthWriteEnable=VK_FALSE;
    const bool frontend_ok=CheckVk(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&pipeline_info,
        nullptr,&state.frontend_pipeline),"vkCreateGraphicsPipelines(frontend_no_depth)")&&
        CreateVrPanel(physical_device,device,pipeline_info,&state.vr_panel);
    depth.depthTestEnable=VK_TRUE;depth.depthWriteEnable=VK_FALSE;
    blend_attachment.blendEnable=VK_TRUE;
    blend_attachment.srcColorBlendFactor=VK_BLEND_FACTOR_SRC_ALPHA;
    blend_attachment.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend_attachment.colorBlendOp=VK_BLEND_OP_ADD;
    blend_attachment.srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE;
    blend_attachment.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend_attachment.alphaBlendOp=VK_BLEND_OP_ADD;
    bool ghost_ok=CheckVk(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&pipeline_info,
        nullptr,&state.ghost_pipeline),"vkCreateGraphicsPipelines(ghost_depth_test)");
    depth.depthCompareOp=VK_COMPARE_OP_LESS_OR_EQUAL;
    ghost_ok=CheckVk(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&pipeline_info,
        nullptr,&state.ghost_equal_pipeline),"vkCreateGraphicsPipelines(ghost_equal_depth)")&&ghost_ok;
    const auto color_mask=blend_attachment.colorWriteMask;
    depth.depthCompareOp=VK_COMPARE_OP_LESS;depth.depthWriteEnable=VK_TRUE;
    blend_attachment.blendEnable=VK_FALSE;blend_attachment.colorWriteMask=0;
    ghost_ok=CheckVk(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&pipeline_info,
        nullptr,&state.ghost_prepass_pipeline),"vkCreateGraphicsPipelines(ghost_depth_prepass)")&&ghost_ok;
    blend_attachment.colorWriteMask=color_mask;
    ghost_ok=CreateSurfacePipelines(device,pipeline_info,depth,blend_attachment,rasterization,&state.surface_pass)&&ghost_ok;
    ghost_ok=CreateMeshPipelines(device,pipeline_info,{state.pipeline,state.mover_pipeline,state.ghost_pipeline,state.ghost_equal_pipeline,
        state.ghost_prepass_pipeline},state.map_id==1,!state.dark_lights.empty(),&state.meshes)&&ghost_ok;
    depth.depthWriteEnable=VK_TRUE;blend_attachment.blendEnable=VK_FALSE;
    vkDestroyShaderModule(device, fragment_shader, nullptr);
    vkDestroyShaderModule(device, vertex_shader, nullptr);
    if (!pipeline_ok || !mover_ok || !frontend_ok || !ghost_ok || !mirror_ok || !wood_ok) {
        DestroyGpu();
        return false;
    }

    gpu_stage("GPU_WORLD_PIPELINES_READY");
    VkPushConstantRange particle_push_range{};
    particle_push_range.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    particle_push_range.size = sizeof(ParticlePushConstants);
    VkPipelineLayoutCreateInfo particle_layout_info{};
    particle_layout_info.sType =
        VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    particle_layout_info.setLayoutCount = 1;
    particle_layout_info.pSetLayouts = &state.descriptor_set_layout;
    particle_layout_info.pushConstantRangeCount = 1;
    particle_layout_info.pPushConstantRanges = &particle_push_range;
    if (!CheckVk(vkCreatePipelineLayout(
                     device, &particle_layout_info, nullptr,
                     &state.particle_pipeline_layout),
                 "vkCreatePipelineLayout(particle)")) {
        DestroyGpu();
        return false;
    }
    const VkShaderModule particle_vertex_shader = CreateShaderModule(
        device, kParticleVertexSpirv, kParticleVertexSpirvSize);
    const VkShaderModule particle_fragment_shader = CreateShaderModule(
        device, kParticleFragmentSpirv, kParticleFragmentSpirvSize);
    if (particle_vertex_shader == VK_NULL_HANDLE ||
        particle_fragment_shader == VK_NULL_HANDLE) {
        if (particle_fragment_shader != VK_NULL_HANDLE) {
            vkDestroyShaderModule(device, particle_fragment_shader, nullptr);
        }
        if (particle_vertex_shader != VK_NULL_HANDLE) {
            vkDestroyShaderModule(device, particle_vertex_shader, nullptr);
        }
        DestroyGpu();
        return false;
    }
    VkPipelineShaderStageCreateInfo particle_stages[2]{};
    particle_stages[0].sType =
        VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    particle_stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    particle_stages[0].module = particle_vertex_shader;
    particle_stages[0].pName = "main";
    particle_stages[1].sType =
        VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    particle_stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    particle_stages[1].module = particle_fragment_shader;
    particle_stages[1].pName = "main";
    VkVertexInputBindingDescription particle_binding{};
    particle_binding.binding = 0;
    particle_binding.stride = sizeof(ParticleGpuVertex);
    particle_binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    VkVertexInputAttributeDescription particle_attributes[3]{};
    particle_attributes[0] = {
        0, 0, VK_FORMAT_R32G32B32_SFLOAT,
        static_cast<std::uint32_t>(offsetof(ParticleGpuVertex, position))};
    particle_attributes[1] = {
        1, 0, VK_FORMAT_R32G32_SFLOAT,
        static_cast<std::uint32_t>(offsetof(ParticleGpuVertex, texture_uv))};
    particle_attributes[2]={2,0,VK_FORMAT_R32G32B32A32_SFLOAT,
        static_cast<std::uint32_t>(offsetof(ParticleGpuVertex,color))};
    VkPipelineVertexInputStateCreateInfo particle_vertex_input{};
    particle_vertex_input.sType =
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    particle_vertex_input.vertexBindingDescriptionCount = 1;
    particle_vertex_input.pVertexBindingDescriptions = &particle_binding;
    particle_vertex_input.vertexAttributeDescriptionCount = 3;
    particle_vertex_input.pVertexAttributeDescriptions = particle_attributes;
    pipeline_info.pStages = particle_stages;
    pipeline_info.pVertexInputState = &particle_vertex_input;
    pipeline_info.layout = state.particle_pipeline_layout;
    depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    depth.depthWriteEnable = VK_FALSE;
    blend_attachment.blendEnable = VK_TRUE;
    blend_attachment.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    blend_attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    blend_attachment.colorBlendOp = VK_BLEND_OP_ADD;
    // RGB emission must preserve the opaque-world SSR mask in destination A.
    blend_attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    blend_attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blend_attachment.alphaBlendOp = VK_BLEND_OP_ADD;
    const bool particle_pipeline_ok = CheckVk(
        vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipeline_info,
                                  nullptr, &state.particle_pipeline),
        "vkCreateGraphicsPipelines(particle)");
    // ParticleFX pipelines share particle.vert, the layout and
    // this depth state. A failure only turns world-fx drawing off.
    if(particle_pipeline_ok&&!CreateParticleFxGpu(state.particle_fx_gpu,physical_device,device,pipeline_info,
        particle_stages,blend,blend_attachment)){
        HPVR_LOGE("[hpvr.quest.particles] gpu=FAILED (world fx drawing off)");
        DestroyParticleFxGpu(state.particle_fx_gpu,device);
    }
    vkDestroyShaderModule(device, particle_fragment_shader, nullptr);
    vkDestroyShaderModule(device, particle_vertex_shader, nullptr);
    if (!particle_pipeline_ok) {
        DestroyGpu();
        return false;
    }
    depth.depthWriteEnable = VK_TRUE;
    blend_attachment.blendEnable = VK_FALSE;

    VkPushConstantRange wand_push_range{};
    wand_push_range.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    wand_push_range.size = sizeof(WandPushConstants);
    VkPipelineLayoutCreateInfo wand_layout_info{};
    wand_layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    wand_layout_info.pushConstantRangeCount = 1;
    wand_layout_info.pPushConstantRanges = &wand_push_range;
    if (!CheckVk(vkCreatePipelineLayout(device, &wand_layout_info, nullptr,
                                        &state.wand_pipeline_layout),
                 "vkCreatePipelineLayout(wand)")) {
        DestroyGpu();
        return false;
    }
    const VkShaderModule wand_vertex_shader = CreateShaderModule(
        device, kWandVertexSpirv, kWandVertexSpirvSize);
    const VkShaderModule wand_fragment_shader = CreateShaderModule(
        device, kWandFragmentSpirv, kWandFragmentSpirvSize);
    if (wand_vertex_shader == VK_NULL_HANDLE ||
        wand_fragment_shader == VK_NULL_HANDLE) {
        if (wand_fragment_shader != VK_NULL_HANDLE) {
            vkDestroyShaderModule(device, wand_fragment_shader, nullptr);
        }
        if (wand_vertex_shader != VK_NULL_HANDLE) {
            vkDestroyShaderModule(device, wand_vertex_shader, nullptr);
        }
        DestroyGpu();
        return false;
    }
    VkPipelineShaderStageCreateInfo wand_stages[2]{};
    wand_stages[0].sType =
        VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    wand_stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    wand_stages[0].module = wand_vertex_shader;
    wand_stages[0].pName = "main";
    wand_stages[1].sType =
        VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    wand_stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    wand_stages[1].module = wand_fragment_shader;
    wand_stages[1].pName = "main";
    VkVertexInputBindingDescription wand_binding{};
    wand_binding.binding = 0;
    wand_binding.stride = sizeof(WandGpuVertex);
    wand_binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    VkVertexInputAttributeDescription wand_attributes[2]{};
    wand_attributes[0] = {
        0, 0, VK_FORMAT_R32G32B32_SFLOAT,
        static_cast<std::uint32_t>(offsetof(WandGpuVertex, position))};
    wand_attributes[1] = {
        1, 0, VK_FORMAT_R32G32B32A32_SFLOAT,
        static_cast<std::uint32_t>(offsetof(WandGpuVertex, color))};
    VkPipelineVertexInputStateCreateInfo wand_vertex_input{};
    wand_vertex_input.sType =
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    wand_vertex_input.vertexBindingDescriptionCount = 1;
    wand_vertex_input.pVertexBindingDescriptions = &wand_binding;
    wand_vertex_input.vertexAttributeDescriptionCount = 2;
    wand_vertex_input.pVertexAttributeDescriptions = wand_attributes;
    pipeline_info.pStages = wand_stages;
    pipeline_info.pVertexInputState = &wand_vertex_input;
    pipeline_info.layout = state.wand_pipeline_layout;
    depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    const bool wand_pipeline_ok = CheckVk(
        vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipeline_info,
                                  nullptr, &state.wand_pipeline),
        "vkCreateGraphicsPipelines(wand)");
    depth.depthWriteEnable = VK_FALSE;
    blend_attachment.blendEnable = VK_TRUE;
    blend_attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blend_attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    blend_attachment.colorBlendOp = VK_BLEND_OP_ADD;
    blend_attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    blend_attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blend_attachment.alphaBlendOp = VK_BLEND_OP_ADD;
    const bool effect_pipeline_ok = wand_pipeline_ok && CheckVk(
        vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipeline_info,
                                  nullptr, &state.effect_pipeline),
        "vkCreateGraphicsPipelines(effect)");
    depth.depthTestEnable=VK_FALSE;
    blend_attachment.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    const bool death_ok=CheckVk(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&pipeline_info,nullptr,&state.death_pipeline),"vkCreateGraphicsPipelines(death_fade)");
    // Cloaked hands and wand (weapon.Opacity = pawn Opacity): nearest surface, then alpha.
    depth.depthTestEnable=VK_TRUE;
    const bool cloak_ok=CheckVk(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&pipeline_info,nullptr,&state.wand_cloak_pipeline),"vkCreateGraphicsPipelines(wand_cloak)");
    depth.depthWriteEnable=VK_TRUE;
    const auto wand_color_mask=blend_attachment.colorWriteMask;blend_attachment.colorWriteMask=0;
    const bool cloak_depth_ok=CheckVk(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&pipeline_info,nullptr,&state.wand_cloak_depth),"vkCreateGraphicsPipelines(wand_cloak_depth)");
    blend_attachment.colorWriteMask=wand_color_mask;depth.depthWriteEnable=VK_FALSE;depth.depthTestEnable=VK_FALSE;
    vkDestroyShaderModule(device, wand_fragment_shader, nullptr);
    vkDestroyShaderModule(device, wand_vertex_shader, nullptr);
    if (!wand_pipeline_ok || !effect_pipeline_ok || !death_ok || !cloak_ok || !cloak_depth_ok) {
        DestroyGpu();
        return false;
    }

    if(!CreateBuffer(physical_device,device,kErrorNoticeVertexCapacity*sizeof(GpuVertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,&state.notice_buffer,&state.notice_memory)||
        vkMapMemory(device,state.notice_memory,0,VK_WHOLE_SIZE,0,&state.notice_mapped)!=VK_SUCCESS){
        DestroyGpu();return false;
    }
    if(!CreateBuffer(physical_device,device,subtitles::kVertexCapacity*sizeof(GpuVertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,&state.subtitle_buffer,&state.subtitle_memory)||
        vkMapMemory(device,state.subtitle_memory,0,VK_WHOLE_SIZE,0,&state.subtitle_mapped)!=VK_SUCCESS){
        DestroyGpu();return false;
    }
    state.subtitle_generation=~0ULL;state.subtitle_count=0;
    state.notice_dirty=true;
    gpu_stage("GPU_ALL_PIPELINES_READY");
    if(HasBroomHoopRings(state.map_id)&&(!CreateBuffer(physical_device,device,kBroomHoopVertexCapacity*sizeof(ParticleGpuVertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,&state.broom_particle_buffer,&state.broom_particle_memory)||
        vkMapMemory(device,state.broom_particle_memory,0,VK_WHOLE_SIZE,0,&state.broom_particle_mapped)!=VK_SUCCESS)){
        DestroyGpu();return false;
    }
    if(auto& poser=state.fluffy_poser;poser.loaded&&(!CreateBuffer(physical_device,device,FluffyPoser::kSlots*poser.frame.size()*sizeof(GpuVertex),
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,&poser.buffer,&poser.memory)||
        vkMapMemory(device,poser.memory,0,VK_WHOLE_SIZE,0,&poser.mapped)!=VK_SUCCESS)){
        DestroyGpu();return false;
    }
    if(!CreateBuffer(physical_device,device,kMaximumOriginalSpellParticles*6*sizeof(ParticleGpuVertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,&state.spell_particle_buffer,&state.spell_particle_memory)||
        vkMapMemory(device,state.spell_particle_memory,0,VK_WHOLE_SIZE,0,&state.spell_particle_mapped)!=VK_SUCCESS){
        DestroyGpu();return false;
    }
    const auto candle_count=std::count_if(state.flames.begin(),state.flames.end(),[](const auto& flame){return flame.scale<.5F;});
    state.candle_particle_capacity=static_cast<std::uint32_t>(std::clamp<std::ptrdiff_t>(candle_count,1,4096))*12+
        static_cast<std::uint32_t>((std::min(state.ambient_emitters.size(),ambient::kMaximumAmbientEmitters)+
            std::min(state.lock_emitters.size(),ambient::kMaximumAmbientEmitters))*ambient::kMaximumAmbientParticlesPerEmitter*6)+
        (HasCreatureRuntime(state.map_id)?256U*6U:0U)+  // spike sprites
        (HasFinaleRuntime(state.map_id)?static_cast<std::uint32_t>(kFinaleSpriteBolts)*2U*6U:0U)+  // Voldemort bolts
        (state.culling.preview_row?static_cast<std::uint32_t>(perf::kQuest3Budget.torch_flames)*perf::kTorchVerticesPerFlame:0U);  // batched torches
    if(!CreateBuffer(physical_device,device,state.candle_particle_capacity*sizeof(ParticleGpuVertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,&state.candle_particle_buffer,&state.candle_particle_memory)||
        vkMapMemory(device,state.candle_particle_memory,0,VK_WHOLE_SIZE,0,&state.candle_particle_mapped)!=VK_SUCCESS){
        DestroyGpu();return false;
    }
    SetPerformance({});
    const bool audio_started = state.audio.Start();
    if (!audio_started) {
        HPVR_LOGE("[hpvr.quest.audio] status=START_REJECTED");
    } else {
        HPVR_LOGI("[hpvr.quest.audio] status=RUNNING rate=48000 channels=2");
    }
    gpu_stage("GPU_AUDIO_START_COMPLETE");
    if (state.intro_cutscene.playing) {
        HPVR_LOGI(
            "[hpvr.quest.cutscene] status=STARTED object=CutScene4 "
            "trigger=LEVEL_LOAD vr_camera=POSITION_ONLY_HEAD_TRACKED");
    }

    HPVR_LOGI(
        "[hpvr.quest.scene.gpu] status=READY vertices=%zu vertex_bytes=%llu "
        "texture_bytes=%llu layers=%u wand_vertices=%zu wand_bytes=%llu "
        "guide_vertices=%zu guide_bytes=%llu radial_glow_vertices=%zu "
        "radial_glow_bytes=%llu particle_vertices=%zu particle_bytes=%llu "
        "fire_particles=OWNED_POTFIRE08 color_grade=UE1_GAMMA "
        "exposure=1.35 gamma=0.92 alpha_falloff=SMOOTH",
        state.vertices.size(), static_cast<unsigned long long>(vertex_bytes),
        static_cast<unsigned long long>(texture_bytes), state.texture_layers,
        state.wand_vertices.size(),
        static_cast<unsigned long long>(wand_vertex_bytes), kGuideQuad.size(),
        static_cast<unsigned long long>(guide_vertex_bytes),
        state.glow_vertices.size(),
        static_cast<unsigned long long>(glow_vertex_bytes),
        kParticleQuad.size(),
        static_cast<unsigned long long>(particle_vertex_bytes));
    return true;
}

void QuestScene::DestroyGpu() {
    state_->reflections.Destroy();
    state_->mirror_target.Destroy();
    State& state = *state_;
    state.audio.Stop();
    if (state.device == VK_NULL_HANDLE) {
        return;
    }
    if (state.abyss_uniform_mapped) vkUnmapMemory(state.device, state.abyss_uniform_memory);
    if (state.abyss_uniform_buffer) vkDestroyBuffer(state.device, state.abyss_uniform_buffer, nullptr);
    if (state.abyss_uniform_memory) vkFreeMemory(state.device, state.abyss_uniform_memory, nullptr);
    state.abyss_uniform_mapped = nullptr; state.abyss_uniform_buffer = VK_NULL_HANDLE; state.abyss_uniform_memory = VK_NULL_HANDLE;
    state.abyss_uniform_stride = state.abyss_frame_slots = state.abyss_disabled_offset = 0;
    if (state.pipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(state.device, state.pipeline, nullptr);
    }
    if(state.mover_pipeline)vkDestroyPipeline(state.device,state.mover_pipeline,nullptr);
    DestroyWoodPass(state.device,&state.wood);
    DestroyMeshCache(state.device,&state.meshes);
    DestroyVrPanel(state.device,&state.vr_panel);
    if(state.mirror_capture_blend)vkDestroyPipeline(state.device,state.mirror_capture_blend,nullptr);
    state.mirror_capture_blend=VK_NULL_HANDLE;
    if(state.mirror_capture_pipeline)vkDestroyPipeline(state.device,state.mirror_capture_pipeline,nullptr);
    if(state.mirror_composite_pipeline)vkDestroyPipeline(state.device,state.mirror_composite_pipeline,nullptr);
    if(state.mirror_veil_pipeline)vkDestroyPipeline(state.device,state.mirror_veil_pipeline,nullptr);
    if(state.mirror_layout)vkDestroyPipelineLayout(state.device,state.mirror_layout,nullptr);
    state.mirror_capture_pipeline=state.mirror_composite_pipeline=state.mirror_veil_pipeline=VK_NULL_HANDLE;state.mirror_layout=VK_NULL_HANDLE;
    if(state.death_pipeline)vkDestroyPipeline(state.device,state.death_pipeline,nullptr);
    for(auto* pipeline:{&state.wand_cloak_depth,&state.wand_cloak_pipeline}){
        if(*pipeline)vkDestroyPipeline(state.device,*pipeline,nullptr);
        *pipeline=VK_NULL_HANDLE;
    }
    state.mover_pipeline=state.death_pipeline=VK_NULL_HANDLE;
    if (state.wand_pipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(state.device, state.wand_pipeline, nullptr);
    }
    if (state.effect_pipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(state.device, state.effect_pipeline, nullptr);
    }
    if (state.particle_pipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(state.device, state.particle_pipeline, nullptr);
    }
    if (state.pipeline_layout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(state.device, state.pipeline_layout, nullptr);
    }
    if(state.frontend_pipeline!=VK_NULL_HANDLE)vkDestroyPipeline(state.device,state.frontend_pipeline,nullptr);
    if(state.ghost_pipeline!=VK_NULL_HANDLE)vkDestroyPipeline(state.device,state.ghost_pipeline,nullptr);
    if(state.ghost_prepass_pipeline!=VK_NULL_HANDLE)vkDestroyPipeline(state.device,state.ghost_prepass_pipeline,nullptr);
    if(state.ghost_equal_pipeline!=VK_NULL_HANDLE)vkDestroyPipeline(state.device,state.ghost_equal_pipeline,nullptr);
    if (state.wand_pipeline_layout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(state.device, state.wand_pipeline_layout,
                                nullptr);
    }
    if (state.particle_pipeline_layout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(state.device, state.particle_pipeline_layout,
                                nullptr);
    }
    if (state.descriptor_pool != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(state.device, state.descriptor_pool, nullptr);
    }
    if (state.descriptor_set_layout != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(state.device, state.descriptor_set_layout,
                                     nullptr);
    }
    if (state.sampler != VK_NULL_HANDLE) {
        vkDestroySampler(state.device, state.sampler, nullptr);
    }
    if (state.lightmap_sampler != VK_NULL_HANDLE) {
        vkDestroySampler(state.device, state.lightmap_sampler, nullptr);
    }
    if (state.lightmap_view != VK_NULL_HANDLE) {
        vkDestroyImageView(state.device, state.lightmap_view, nullptr);
    }
    if (state.lightmap_image != VK_NULL_HANDLE) {
        vkDestroyImage(state.device, state.lightmap_image, nullptr);
    }
    if (state.lightmap_memory != VK_NULL_HANDLE) {
        vkFreeMemory(state.device, state.lightmap_memory, nullptr);
    }
    if (state.texture_view != VK_NULL_HANDLE) {
        vkDestroyImageView(state.device, state.texture_view, nullptr);
    }
    if (state.texture_image != VK_NULL_HANDLE) {
        vkDestroyImage(state.device, state.texture_image, nullptr);
    }
    if (state.texture_memory != VK_NULL_HANDLE) {
        vkFreeMemory(state.device, state.texture_memory, nullptr);
    }
    if (state.vertex_buffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(state.device, state.vertex_buffer, nullptr);
    }
    if (state.vertex_memory != VK_NULL_HANDLE) {
        vkFreeMemory(state.device, state.vertex_memory, nullptr);
    }
    if(auto& poser=state.fluffy_poser;true){
        if(poser.mapped)vkUnmapMemory(state.device,poser.memory);
        if(poser.buffer)vkDestroyBuffer(state.device,poser.buffer,nullptr);
        if(poser.memory)vkFreeMemory(state.device,poser.memory,nullptr);
        poser.mapped=nullptr;poser.buffer=VK_NULL_HANDLE;poser.memory=VK_NULL_HANDLE;poser.active=false;
    }
    if(state.broom_particle_mapped)vkUnmapMemory(state.device,state.broom_particle_memory);
    if(state.broom_avatar_buffer)vkDestroyBuffer(state.device,state.broom_avatar_buffer,nullptr);
    if(state.broom_avatar_memory)vkFreeMemory(state.device,state.broom_avatar_memory,nullptr);
    state.broom_avatar_buffer=VK_NULL_HANDLE;state.broom_avatar_memory=VK_NULL_HANDLE;
    DestroySurfacePass(state.device,&state.surface_pass);
    DestroyDynamicLightTiles(state.device,&state.dynamic_light);
    if(state.sky_backdrop_buffer)vkDestroyBuffer(state.device,state.sky_backdrop_buffer,nullptr);
    if(state.sky_backdrop_memory)vkFreeMemory(state.device,state.sky_backdrop_memory,nullptr);
    state.sky_backdrop_buffer=VK_NULL_HANDLE;state.sky_backdrop_memory=VK_NULL_HANDLE;
    state.sky_prepass_vertices=state.backdrop_prepass_vertices=0;state.sky_windows={};
    if(state.broom_particle_buffer)vkDestroyBuffer(state.device,state.broom_particle_buffer,nullptr);
    if(state.broom_particle_memory)vkFreeMemory(state.device,state.broom_particle_memory,nullptr);
    state.broom_particle_mapped=nullptr;state.broom_particle_buffer=VK_NULL_HANDLE;state.broom_particle_memory=VK_NULL_HANDLE;
    if(state.spell_particle_mapped)vkUnmapMemory(state.device,state.spell_particle_memory);
    if(state.spell_particle_buffer)vkDestroyBuffer(state.device,state.spell_particle_buffer,nullptr);
    if(state.spell_particle_memory)vkFreeMemory(state.device,state.spell_particle_memory,nullptr);
    state.spell_particle_mapped=nullptr;state.spell_particle_buffer=VK_NULL_HANDLE;state.spell_particle_memory=VK_NULL_HANDLE;
    DestroyParticleFxGpu(state.particle_fx_gpu,state.device);
    if(state.candle_particle_mapped)vkUnmapMemory(state.device,state.candle_particle_memory);
    if(state.candle_particle_buffer)vkDestroyBuffer(state.device,state.candle_particle_buffer,nullptr);
    if(state.candle_particle_memory)vkFreeMemory(state.device,state.candle_particle_memory,nullptr);
    state.candle_particle_mapped=nullptr;state.candle_particle_buffer=VK_NULL_HANDLE;
    state.candle_particle_memory=VK_NULL_HANDLE;state.candle_particle_capacity=0;
    if(state.notice_mapped)vkUnmapMemory(state.device,state.notice_memory);
    if(state.notice_buffer)vkDestroyBuffer(state.device,state.notice_buffer,nullptr);
    if(state.notice_memory)vkFreeMemory(state.device,state.notice_memory,nullptr);
    state.notice_mapped=nullptr;state.notice_buffer=VK_NULL_HANDLE;state.notice_memory=VK_NULL_HANDLE;state.notice_count=0;
    if(state.subtitle_mapped)vkUnmapMemory(state.device,state.subtitle_memory);
    if(state.subtitle_buffer)vkDestroyBuffer(state.device,state.subtitle_buffer,nullptr);
    if(state.subtitle_memory)vkFreeMemory(state.device,state.subtitle_memory,nullptr);
    state.subtitle_mapped=nullptr;state.subtitle_buffer=VK_NULL_HANDLE;state.subtitle_memory=VK_NULL_HANDLE;state.subtitle_count=0;
    if (state.wand_vertex_buffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(state.device, state.wand_vertex_buffer, nullptr);
    }
    if (state.wand_vertex_memory != VK_NULL_HANDLE) {
        vkFreeMemory(state.device, state.wand_vertex_memory, nullptr);
    }
    if (state.guide_vertex_buffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(state.device, state.guide_vertex_buffer, nullptr);
    }
    if (state.guide_vertex_memory != VK_NULL_HANDLE) {
        vkFreeMemory(state.device, state.guide_vertex_memory, nullptr);
    }
    if (state.glow_vertex_buffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(state.device, state.glow_vertex_buffer, nullptr);
    }
    if (state.glow_vertex_memory != VK_NULL_HANDLE) {
        vkFreeMemory(state.device, state.glow_vertex_memory, nullptr);
    }
    if (state.particle_vertex_buffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(state.device, state.particle_vertex_buffer, nullptr);
    }
    if (state.particle_vertex_memory != VK_NULL_HANDLE) {
        vkFreeMemory(state.device, state.particle_vertex_memory, nullptr);
    }
    state.vertex_buffer = VK_NULL_HANDLE;
    state.vertex_memory = VK_NULL_HANDLE;
    if(state.culling.index_buffer)vkDestroyBuffer(state.device,state.culling.index_buffer,nullptr);
    if(state.culling.index_memory)vkFreeMemory(state.device,state.culling.index_memory,nullptr);
    state.culling.index_buffer=VK_NULL_HANDLE;state.culling.index_memory=VK_NULL_HANDLE;
    DestroyStaticWorld(state.device,&state.static_world);
    state.wand_vertex_buffer = VK_NULL_HANDLE;
    state.wand_vertex_memory = VK_NULL_HANDLE;
    state.guide_vertex_buffer = VK_NULL_HANDLE;
    state.guide_vertex_memory = VK_NULL_HANDLE;
    state.glow_vertex_buffer = VK_NULL_HANDLE;
    state.glow_vertex_memory = VK_NULL_HANDLE;
    state.particle_vertex_buffer = VK_NULL_HANDLE;
    state.particle_vertex_memory = VK_NULL_HANDLE;
    state.texture_image = VK_NULL_HANDLE;
    state.texture_memory = VK_NULL_HANDLE;
    state.texture_view = VK_NULL_HANDLE;
    state.sampler = VK_NULL_HANDLE;
    state.lightmap_image = VK_NULL_HANDLE;
    state.lightmap_memory = VK_NULL_HANDLE;
    state.lightmap_view = VK_NULL_HANDLE;
    state.lightmap_sampler = VK_NULL_HANDLE;
    state.descriptor_set_layout = VK_NULL_HANDLE;
    state.descriptor_pool = VK_NULL_HANDLE;
    state.descriptor_set = VK_NULL_HANDLE;
    state.pipeline_layout = VK_NULL_HANDLE;
    state.pipeline = VK_NULL_HANDLE;
    state.frontend_pipeline = VK_NULL_HANDLE;
    state.ghost_pipeline = VK_NULL_HANDLE;
    state.ghost_prepass_pipeline = state.ghost_equal_pipeline = VK_NULL_HANDLE;
    state.wand_pipeline_layout = VK_NULL_HANDLE;
    state.wand_pipeline = VK_NULL_HANDLE;
    state.effect_pipeline = VK_NULL_HANDLE;
    state.particle_pipeline_layout = VK_NULL_HANDLE;
    state.particle_pipeline = VK_NULL_HANDLE;
    state.physical_device = VK_NULL_HANDLE;
    state.device = VK_NULL_HANDLE;
    state.queue = VK_NULL_HANDLE;
    state.queue_family = 0;
}

VrSettings QuestScene::GetVrSettings() const{return state_->frontend.vr;}
void QuestScene::SetPerformance(const PerformanceSnapshot& performance){
    state_->frontend.performance=performance; // shown by QuestFrontEnd::VrView
}
bool QuestScene::VrMenuOpen() const{return state_->frontend.VrPanel();}
bool QuestScene::TakeRecenterRequest(){return std::exchange(state_->recenter_wanted,false);}
void QuestScene::RefreshErrorNotice(){
    RefreshSubtitlePanel(); // same post-frame upload point
    auto& s=*state_;if(!s.notice_mapped)return;
    const auto& text=s.frontend.error_notice;
    if(!s.notice_dirty&&text==s.notice_text)return;
    s.notice_dirty=false;s.notice_text=text;s.notice_count=0;
    const auto glyph=s.front_draws.find("glyph_65");
    if(text.empty()||glyph==s.front_draws.end()||!glyph->second.count)return;
    // Same quad encoding as baked menu tiles, in 640x480 menu units above the logo.
    const auto base=s.vertices[glyph->second.first+s.meshes.front_shift].texture_layer-s.frontend.assets.font;
    auto* out=static_cast<GpuVertex*>(s.notice_mapped);
    const auto quad=[&](float x,float y,float w,float h,float u,float v,float uw,float vh,std::uint32_t layer,std::uint32_t tint){
        if(s.notice_count+6>kErrorNoticeVertexCapacity)return;
        const float px=(x-320)*.004375F,py=(240-y)*.004375F,pw=w*.004375F,ph=h*.004375F;
        for(const auto& corner:std::array<std::array<float,2>,6>{{{0,0},{0,1},{1,1},{0,0},{1,1},{1,0}}})
            out[s.notice_count++]={{px+corner[0]*pw,py-corner[1]*ph,0},{u+corner[0]*uw,v+corner[1]*vh},{0,0},
                layer,0x40000002U,0U,tint};
    };
    const auto lines=ErrorNoticeLines(text);
    const float top=236-17*float(lines.size())-10;
    quad(20,top,600,17*float(lines.size())+14,0,0,1,1,base+s.frontend.assets.white,0x100a40);
    for(std::size_t row=0;row<lines.size();++row){
        float x=28;
        for(const unsigned char ch:lines[row]){
            if(ch>32&&ch<127)quad(x,top+7+17*float(row),9,12.6F,float(ch%16*16+2)/256,float(ch/16*16+2)/256,5.0F/256,7.0F/256,
                base+s.frontend.assets.font,row==0?0x7070ff:0xffffff);
            x+=10.8F;
        }
    }
    HPVR_LOGE("[hpvr.quest.frontend] status=ERROR_NOTICE text=%s",text.c_str());
}
void QuestScene::ToggleVrMenu(){
    if(!IsGpuReady())return;
    state_->frontend.ToggleVrMenu();state_->front_anchor_valid=false;
    state_->audio.SetWandDrawing(false);state_->basic_cast={};
    HPVR_LOGI("[hpvr.quest.vrmenu] visible=%d renderScale=%d ssr=%d",state_->frontend.screen==FrontScreen::Vr,state_->frontend.vr.render_scale,state_->frontend.vr.ssr);
}
bool QuestScene::ResizeReflections(unsigned width,unsigned height,VkFormat color,VkFormat depth){
    auto& s=*state_;ReflectionHistory next;
    if(!IsGpuReady()||!next.Create(s.physical_device,s.device,s.queue,s.queue_family,width,height,color,depth))return false;
    std::swap(s.reflections,next);next.Destroy();s.reflections.Bind(s.descriptor_set);
    return true;
}
void QuestScene::PrepareReflections(std::span<const Matrix4> eyes,unsigned width,unsigned height,bool active){
    if(!IsGpuReady())return;
    auto& s=*state_;auto& wood=s.wood;
    const int strength=HPVR_PERF_SWITCH("ssr",s.frontend.vr.ssr);
    active=active&&strength>0&&s.frontend.WorldVisible()&&!WorldFullyCovered()&&wood.vertex_count&&(WoodInView(wood,eyes)||!HPVR_PERF_SWITCH("woodgate",1));
    bool half=active&&HPVR_PERF_SWITCH("woodhalf",1);
    if(half&&(wood.screen_width!=width||wood.screen_height!=height)){
        (void)vkDeviceWaitIdle(s.device);
        half=CreateWoodTarget(s.device,s.descriptor_set,width,height,&wood);
        // Something has to be bound; without the target the floors keep their plain colour.
        if(!half&&!CreateWoodTarget(s.device,s.descriptor_set,8,8,&wood))HPVR_LOGE("[hpvr.quest.wood] status=TARGET_REJECTED");
    }
    s.reflections.SetWoodTrace({.5F/float(wood.width),.5F/float(wood.height),float(wood.eye_width+kWoodGutter)/float(wood.width),half?1.0F:0.0F});
    s.reflections.Prepare(active,strength,eyes.front(),width,height);
    wood.tracing=half&&s.reflections.Tracing();
}
void QuestScene::RecordReflections(VkCommandBuffer command,std::span<const Matrix4> eyes){
    if(IsGpuReady()&&state_->wood.framebuffer)RecordWoodTrace(command,state_->descriptor_set,state_->abyss_disabled_offset,eyes,&state_->wood);
}
bool QuestScene::ReflectionCaptureEnabled()const{return IsGpuReady()&&state_->reflections.Enabled();}
void QuestScene::CaptureReflections(VkCommandBuffer command,VkImage color,VkImage depth,const Matrix4& matrix,unsigned width,unsigned height){
    if(IsGpuReady())state_->reflections.Capture(command,color,depth,matrix,width,height);
}
#include "quest_mesh_cache_draw.inl"
#include "quest_mirror_runtime.inl"
#include "quest_static_world_draw.inl"
void QuestScene::RecordLightmapUpdates(VkCommandBuffer command){
    auto& s=*state_;
    if(IsGpuReady()){
        const bool open=s.frontend.VrPanel(),shown=open||(s.frontend.debug_pinned&&!s.frontend.Visible()&&!IsCutscenePlaying());
        if(shown||!s.vr_panel.filled)RecordVrPanelUpload(command,shown?s.frontend.VrView():vrpanel::View{},
            open?VrPanelGpu::kPixelsPerFrame:VrPanelGpu::kPixelsWhilePlaying,&s.vr_panel);
        if(!shown)s.vr_panel.current=false;
    }
    if(IsGpuReady())RecordDynamicLightTiles(command,s.lightmap_image,s.dynamic_light,s.world_fx,s.last_player,s.effects_clock.Seconds());
}
#include "quest_subtitle_runtime.inl"
void QuestScene::RecordDraw(
    const VkCommandBuffer command_buffer,
    const std::uint32_t width,
    const std::uint32_t height,
    const std::array<float, 16>& view_projection,unsigned frame_slot) const {
    const State& state = *state_;
    if (!IsGpuReady()) {
        return;
    }
    HPVR_LOG_DRAWS();HPVR_DRAW_GROUP(0);
    VkViewport viewport{};
    viewport.y = static_cast<float>(height);
    viewport.width = static_cast<float>(width);
    viewport.height = -static_cast<float>(height);
    viewport.minDepth = 0.0F;
    viewport.maxDepth = 1.0F;
    VkRect2D scissor{};
    scissor.extent = {width, height};
    vkCmdSetViewport(command_buffer, 0, 1, &viewport);
    vkCmdSetScissor(command_buffer, 0, 1, &scissor);
    vkCmdBindPipeline(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                      state.pipeline);
    auto abyss_offset = state.abyss_disabled_offset;
    if (state.map_id == 1 && state.abyss_fog.count && frame_slot < state.abyss_frame_slots) {
        // The caller has waited this swapchain image's fence. Separate eye slots
        // prevent either eye or another in-flight image from overwriting this data.
        const auto uniform = MakeAbyssFogUniform(state.abyss_fog, state.abyss_scene_to_source,
                                               view_projection, width, height);
        abyss_offset = frame_slot * state.abyss_uniform_stride;
        std::memcpy(static_cast<std::uint8_t*>(state.abyss_uniform_mapped) + abyss_offset,
                    &uniform, sizeof(uniform));
    }
    vkCmdBindDescriptorSets(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            state.pipeline_layout, 0, 1,
                            &state.descriptor_set, 1, &abyss_offset);
    constexpr VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(command_buffer, 0, 1, &state.vertex_buffer, &offset);
    if(!state.frontend.WorldVisible())return;
    // Scene rendering continues behind world-anchored VR panels.
    const AuthoredDarkLightPush no_dark_lights{};
    auto map_lights=no_dark_lights;
    if(state.map_id==kHogwartsReturnMapId||UsesEyeRelativeSky(state.map_id)){  // every eye-relative sky row
        Matrix4 inverse{};
        auto eye=state.last_player;
        if(InvertReflectionMatrix(view_projection,inverse)&&std::abs(inverse[11])>1e-6F){
            for(unsigned axis=0;axis<3;++axis)eye[axis]=inverse[8+axis]/inverse[11];
        }
        // Negative radius reserves this slot for the sky origin, not a light.
        map_lights.position_radius[0]={eye[0],eye[1],eye[2],-1.0F};
    }
    SetSurfaceClock(map_lights,state.effects_clock.Seconds());  // pan, ripple, fire frame
#ifdef HPVR_DEVELOPER_MAPS
    {   // Pose log, left eye, about once a second: eye position and view heading in scene metres (the
        // same frame as hpvr_quest_cook_audit's scene_m column) plus Harry's position.
        static unsigned pose_calls=0;
        Matrix4 inverse{};
        if((frame_slot%2U)==0U&&(pose_calls++%90U)==0U&&InvertReflectionMatrix(view_projection,inverse)&&std::abs(inverse[11])>1e-6F){
            // Column-major inverse view-projection applied to the NDC point (0,0,z,1).
            const auto unproject=[&](float z){std::array<float,3> p{};const float w=inverse[11]*z+inverse[15];
                for(unsigned a=0;a<3;++a)p[a]=(inverse[8+a]*z+inverse[12+a])/w;return p;};
            const auto eye=std::array<float,3>{inverse[8]/inverse[11],inverse[9]/inverse[11],inverse[10]/inverse[11]};
            const auto far_point=unproject(0.5F),near_point=unproject(0.1F);
            const float forward_x=far_point[0]-near_point[0],forward_z=far_point[2]-near_point[2];
            const float heading=std::atan2(forward_x,-forward_z)*57.29578F;
            // Clip w grows along the view axis; the middle of the picture would be off by the lopsided field of view.
            const float pitch=std::atan2(view_projection[7],std::hypot(view_projection[3],view_projection[11]))*57.29578F;  // up is positive
            HPVR_LOGI("[hpvr.quest.pose] eye_m=%.2f,%.2f,%.2f heading_deg=%.1f harry_m=%.2f,%.2f,%.2f body_m=%.2f,%.2f,%.2f pitch_deg=%.1f",
                eye[0],eye[1],eye[2],heading,state.last_player[0],state.last_player[1],state.last_player[2],
                state.player_capsule[0],state.player_capsule[1],state.player_capsule[2],pitch);  // body_m: capsule centre
        }
    }
#endif
    if(WorldFullyCovered())return;
    vkCmdPushConstants(command_buffer, state.pipeline_layout,
                       VK_SHADER_STAGE_VERTEX_BIT, sizeof(float) * 16,
                       sizeof(map_lights), &map_lights);
    vkCmdPushConstants(command_buffer, state.pipeline_layout,
                       VK_SHADER_STAGE_VERTEX_BIT, 0,
                       sizeof(float) * view_projection.size(),
                       view_projection.data());
    const view_window::Pixels whole_eye{0,0,static_cast<int>(width),static_cast<int>(height)};
    const bool cut_sky=HPVR_PERF_SWITCH("skywin",1)!=0;
    view_window::PixelSet sky_pixels;
    if(!cut_sky)sky_pixels.Add(whole_eye);
    else if(state.sky_backdrop_buffer)sky_pixels=VisibleSkyWindows(state.sky_windows,view_projection,width,height);
#if defined(HPVR_DEVELOPER_MAPS)
    if(static unsigned calls=0;state.sky_backdrop_buffer&&(calls++%90U)<2U){
        long long area=0;for(const auto& p:sky_pixels.view())area+=p.area();
        HPVR_LOGI("[hpvr.quest.sky.window] eye=%u rectangles=%zu percent=%.1f",frame_slot%2U,sky_pixels.view().size(),100.0*double(area)/double(whole_eye.area()));
    }
#endif
    if(state.sky_backdrop_buffer&&!sky_pixels.view().empty()&&HPVR_PERF_SWITCH("sky",1)){
        // Sky room first (no depth), then the backdrop windows as depth-only occluders:
        // the sky stays visible inside each window and the world behind a window fails the depth test.
        vkCmdBindVertexBuffers(command_buffer,0,1,&state.sky_backdrop_buffer,&offset);
        vkCmdBindPipeline(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,state.frontend_pipeline);
        const auto draw_sky=[&](std::uint32_t count,std::uint32_t first){
            for(const auto& p:sky_pixels.view()){
                const VkRect2D window{{p.x0,p.y0},{static_cast<std::uint32_t>(p.x1-p.x0),static_cast<std::uint32_t>(p.y1-p.y0)}};
                vkCmdSetScissor(command_buffer,0,1,&window);vkCmdDraw(command_buffer,count,1,first,0);
            }
            vkCmdSetScissor(command_buffer,0,1,&scissor);
        };
        draw_sky(state.sky_prepass_vertices,0);
        if(state.surface_pass.pass.sky.count){  // translucent sheets inside the sky room
            vkCmdBindVertexBuffers(command_buffer,0,1,&state.surface_pass.buffer,&offset);
            vkCmdBindPipeline(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,state.surface_pass.sky);
            draw_sky(state.surface_pass.pass.sky.count,state.surface_pass.pass.sky.first);
            vkCmdBindVertexBuffers(command_buffer,0,1,&state.sky_backdrop_buffer,&offset);
        }
        vkCmdBindPipeline(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,state.ghost_prepass_pipeline);
        vkCmdDraw(command_buffer,state.backdrop_prepass_vertices,1,state.sky_prepass_vertices,0);
        vkCmdBindPipeline(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,state.pipeline);
        vkCmdBindVertexBuffers(command_buffer,0,1,&state.vertex_buffer,&offset);
    }
    // Preview rows draw only the world runs inside this eye's frustum.
    const auto frustum=perf::FrustumFromMatrix(view_projection);
    const bool static_world=state.static_world.vertices&&HPVR_PERF_SWITCH("static",1);
    // Rows the old path never culled use the spheres only together with the static world.
    const bool culling=state.culling.enabled&&frustum.valid&&(state.culling.preview_row||(static_world&&HPVR_PERF_SWITCH("spheres",1)));
    const auto culled=[&](const std::vector<perf::Sphere>& spheres,std::size_t index,const Matrix4& model){
        return culling&&index<spheres.size()&&!perf::Visible(frustum,perf::TransformSphere(model,spheres[index]));};
    const bool separate_wood=state.wood.vertex_count&&HPVR_PERF_SWITCH("woodhalf",1);
    if(separate_wood)vkCmdBindPipeline(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,state.wood.world);
    const auto culled_clip=[&](const CharacterClip& clip,const Matrix4& model){
        if(!culling)return false;
        const auto sphere=state.culling.clips.find(clip.first_vertex);
        return sphere!=state.culling.clips.end()&&!perf::Visible(frustum,perf::TransformSphere(model,sphere->second));};
    if(HPVR_PERF_SWITCH("back",0))vkCmdBindPipeline(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,state.mover_pipeline);
    if(static_world){
        auto& eye=state.static_world.eye;
        eye.view_projection=view_projection;eye.lights=map_lights;eye.position=state.last_player;
        eye.minimum_angular_radius=state.culling.preview_row?perf::kMinimumAngularRadius:0.0F;
        if(Matrix4 inverse{};InvertReflectionMatrix(view_projection,inverse)&&std::abs(inverse[11])>1e-6F)
            for(unsigned axis=0;axis<3;++axis)eye.position[axis]=inverse[8+axis]/inverse[11];
        state.DrawStaticWorld(command_buffer,frustum,separate_wood);
        if(!separate_wood)state.DrawWorldWood(command_buffer,frustum);
#if defined(HPVR_DEVELOPER_MAPS)
        LogStaticWorld(state.static_world,frame_slot%2U);
#endif
    }else
    if(culling&&state.culling.index_buffer){
        auto eye=state.last_player;
        if(Matrix4 inverse{};InvertReflectionMatrix(view_projection,inverse)&&std::abs(inverse[11])>1e-6F)
            for(unsigned axis=0;axis<3;++axis)eye[axis]=inverse[8+axis]/inverse[11];
        std::vector<perf::DrawRange> ranges;
        const auto stats=perf::VisibleWorldRanges(state.culling.world,frustum,eye,ranges,static_cast<std::size_t>(HPVR_PERF_SWITCH("draws",int(perf::kMaximumWorldDraws))));
        (void)stats;
        vkCmdBindIndexBuffer(command_buffer,state.culling.index_buffer,0,VK_INDEX_TYPE_UINT32);
        for(const auto& range:ranges)vkCmdDrawIndexed(command_buffer,range.count,1,range.first,0,0);
    }else
    if(state.mirrors.empty())vkCmdDraw(command_buffer,state.map_vertex_count,1,0,0);
    else{
        std::vector<std::pair<unsigned,unsigned>> skip;
        for(const auto& mirror:state.mirrors)skip.insert(skip.end(),mirror.ranges.begin(),mirror.ranges.end());
        std::ranges::sort(skip);unsigned first=0;
        for(const auto& range:skip){if(range.first>first)vkCmdDraw(command_buffer,range.first-first,1,first,0);first=range.first+range.second;}
        if(first<state.map_vertex_count)vkCmdDraw(command_buffer,state.map_vertex_count-first,1,first,0);
    }
    if(separate_wood){
        vkCmdBindPipeline(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,state.wood.floor[frame_slot%2U]);
        vkCmdBindVertexBuffers(command_buffer,0,1,&state.wood.vertex_buffer,&offset);
        DrawWoodInView(command_buffer,state.wood,view_projection);
        vkCmdBindVertexBuffers(command_buffer,0,1,&state.vertex_buffer,&offset);
        vkCmdBindPipeline(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,state.pipeline);
    }
    if(HPVR_PERF_SWITCH("back",0))vkCmdBindPipeline(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,state.pipeline);
    if(cut_sky&&state.sky_backdrop_buffer&&state.surface_pass.pass.sky.count&&HPVR_PERF_SWITCH("sky",1)){
        // Such a map has no sky in its room draw. Hairline cracks between the walls showed the first sky pass:
        // fill them where the depth is still clear. No depth write, the reflections read that depth.
        vkCmdBindVertexBuffers(command_buffer,0,1,&state.sky_backdrop_buffer,&offset);
        vkCmdBindPipeline(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,state.ghost_pipeline);
        vkCmdDraw(command_buffer,state.sky_prepass_vertices,1,0,0);
        vkCmdBindVertexBuffers(command_buffer,0,1,&state.surface_pass.buffer,&offset);
        vkCmdBindPipeline(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,state.surface_pass.sky_behind);
        vkCmdDraw(command_buffer,state.surface_pass.pass.sky.count,1,state.surface_pass.pass.sky.first,0);
        vkCmdBindPipeline(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,state.pipeline);
        vkCmdBindVertexBuffers(command_buffer,0,1,&state.vertex_buffer,&offset);
    }
    vkCmdPushConstants(command_buffer,state.pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,
        sizeof(float)*16,sizeof(no_dark_lights),&no_dark_lights);
    HPVR_DRAW_GROUP(1);
    MeshDraws meshes(command_buffer,state);
    meshes.Bind(state.pipeline);
    if(state.map_id!=0){
        for(const auto& prop:state.challenge.props){
            if(state.map_id==2&&state.broom.hoop_indices.contains(prop.reference))continue;
            if(state.dungeonb.loaded()&&state.dungeonb.Destroyed(prop.reference))continue;  // taken ingredient
            if(!PadlockVisible(state.frontend.progress,prop))continue;
            if(state.flykeys.flight_started&&prop.name=="hprops.rememberallbroom")continue;  // CutScene0: Harry has mounted it
            if(HasTrollChase(state.map_id)&&TrollHidesProp(state.troll,prop.reference))continue;  // broken sinks, spawned throwables
            // These owned meshes have single-sided materials and coincident
            // inner/outer faces. Drawing their backs produces depth fighting.
            const bool single_sided=HasCastleRewards(state.map_id)&&(chest::IsChest(prop.name)||prop.name=="hprops.knight");
            meshes.Bind(single_sided?state.mover_pipeline:state.pipeline);
            auto range=ChallengePropDrawRange(prop,ChallengeActivated(state.frontend.progress,prop.reference),state.bean_time);
            if(HasFinaleRuntime(state.map_id))range=FinalePropDrawRange(state.finale,prop,range);  // Bottleflash blue dummies
            auto p=ChallengePropOffset(prop,state.bean_time);
            if(HasTrollChase(state.map_id))p=AddVector(p,TrollPropOffset(state.troll,prop.reference));  // BathroomClub
            if(HasCharmsScene(state.map_id))if(const auto block=state.charms.blocks.find(prop.reference);block!=state.charms.blocks.end())p=AddVector(p,block->second.offset);
            if(state.map_id==2)if(const auto offset=state.broom.prop_offsets.find(prop.reference);offset!=state.broom.prop_offsets.end())p=AddVector(p,offset->second);
            Matrix4 transform{1,0,0,0,0,1,0,0,0,0,1,0,p[0],p[1],p[2],1};
            if(HasFinaleRuntime(state.map_id)&&!FinalePropModel(state.finale,prop.reference,p,prop.minimum,prop.maximum,transform))continue;  // bottles slide, columns tip, wreckage gone
            // A based actor follows its mover's full pose: pedestal rotation
            // turns the dragon statue standing on it, not only translation.
            // The charms scene's AttachTag resolver wins; the generic one covers props on maps without that
            // scene.
            bool attached=false;
            if(HasCharmsScene(state.map_id))if(const auto attachment=state.charms.prop_attachments.find(prop.reference);attachment!=state.charms.prop_attachments.end())
                for(const auto& mover:state.doors)if(mover.actor_reference==attachment->second){
                    transform=AttachedMoverModel(mover,p);attached=true;break;
                }
            if(!attached)(void)AttachedPropTransform(state.world_audio,state.doors,prop.reference,p,&transform); // generic AttachTag
            if(HasTrollChase(state.map_id)&&prop.reference==state.troll.club_actor){const auto m=TrollClubModel(state.troll,p);std::copy(m.begin(),m.end(),transform.begin());}  // club spin
            if(culled(state.culling.props,std::size_t(&prop-state.challenge.props.data()),transform))continue;
            const auto mvp=MultiplyMatrices(view_projection,transform);
            meshes.Draw(mvp,range.second,range.first);
            if(const auto head=KnightHeadRange(state.knight_heads,prop.reference);head.second)meshes.Draw(mvp,head.second,head.first);
        }
        meshes.Bind(state.pipeline);
        if(HasTrollChase(state.map_id))for(const auto& thrown:TrollThrowableDraws(state.troll,state.challenge.props)){  // BaseToiletObjects
            Matrix4 model{};std::copy(thrown.model.begin(),thrown.model.end(),model.begin());
            const auto mvp=MultiplyMatrices(view_projection,model);
            meshes.Draw(mvp,thrown.count,thrown.first);
        }
    }else meshes.Draw(view_projection,state.knights.empty()?state.fixture_vertex_count:state.knights.front().first-state.map_vertex_count,
              state.map_vertex_count);
    for(const auto& knight:state.knights){
        const auto frame=static_cast<unsigned>(knight.time*30)%knight.frames;
        meshes.Draw(view_projection,knight.count,knight.first+frame*knight.count);
    }
    HPVR_DRAW_GROUP(2);
    for (const auto& door : state.doors) {
        if(door.collision_only)continue;
        if(IsMirrorBlocker(door,state.mirrors))continue;
        meshes.Bind(door.two_sided?state.pipeline:state.mover_pipeline);
        const auto origin=MoverPoint(door,{0,0,0});
        const auto x=SubtractVector(MoverPoint(door,{1,0,0}),origin);
        const auto y=SubtractVector(MoverPoint(door,{0,1,0}),origin);
        const auto z=SubtractVector(MoverPoint(door,{0,0,1}),origin);
        const Matrix4 model{x[0],x[1],x[2],0,y[0],y[1],y[2],0,z[0],z[1],z[2],0,origin[0],origin[1],origin[2],1};
        if(culled(state.culling.doors,std::size_t(&door-state.doors.data()),model))continue;
        const auto mvp = MultiplyMatrices(view_projection, model);
        auto dark_lights = BuildAuthoredDarkLightPush(state.dark_lights,
            MoverPoint(door, door.pivot), origin, {x, y, z});
        if (dark_lights.position_radius[1][3] <= 0) SetSurfaceClock(dark_lights, state.effects_clock.Seconds());  // fire frames, ripple
        vkCmdPushConstants(command_buffer, state.pipeline_layout,
            VK_SHADER_STAGE_VERTEX_BIT, sizeof(float) * 16, sizeof(dark_lights), &dark_lights);
        meshes.Lights(dark_lights.position_radius[0][3] > 0 || dark_lights.position_radius[1][3] > 0);
        meshes.Draw(mvp, door.vertex_count, door.first_vertex);
    }
    meshes.Lights(false);
    meshes.Bind(state.pipeline);
    vkCmdPushConstants(command_buffer, state.pipeline_layout,
        VK_SHADER_STAGE_VERTEX_BIT, sizeof(float) * 16, sizeof(no_dark_lights), &no_dark_lights);
    const auto draw_character=[&](std::size_t index){
        // Actors follow after separately transformed mover brushes.
        const CharacterDraw& draw = state.character_draws[index];
        if (draw.child_template || !draw.enabled) return;
        if(state.map_id==2&&state.frontend.vr.first_person_cutscenes&&IsCutscenePlaying()&&
            draw.actor_reference==BroomCameraActor(state.intro_cutscene,state.harry_actor))return;
        if(std::ranges::find(state.cutscene_view.inside,draw.actor_reference)!=state.cutscene_view.inside.end())return;
        if(draw.player){
            ViewPose camera;bool first_person=false;
            (void)GetCinematicCameraPose(&camera,&first_person);
            if(!IsCutscenePlaying()||first_person)return;
        }
        auto offset = state.spell_targets.ReactionOffset(index);
        for (std::size_t axis = 0; axis < 3; ++axis) {
            offset[axis] += state.character_draws[index].cutscene_offset[axis];
        }
        const float angle = draw.yaw - draw.base_yaw;
        const float c = std::cos(angle), s = std::sin(angle);
        const auto rotated = RotateYaw(draw.base_origin, angle);
        for (std::size_t axis = 0; axis < 3; ++axis)
            offset[axis] += draw.base_origin[axis] - rotated[axis];
        const Matrix4 translation{
            c, 0.0F, -s, 0.0F,
            0.0F, 1.0F, 0.0F, 0.0F,
            s, 0.0F, c, 0.0F,
            offset[0], offset[1], offset[2], 1.0F};
        if(culled(state.culling.characters,index,translation))return;
        const bool own_idle=!draw.authored_idle.empty()&&draw.active_clip=="breathe"&&(draw.idles_in_scenes||!state.intro_cutscene.playing||
            std::ranges::none_of(state.intro_cutscene.tracks,[&](const auto& t){return !t.camera&&t.actor_reference==draw.actor_reference;}));
        const auto& clip = draw.clips.at(own_idle?draw.authored_idle:draw.active_clip);
        const bool posed=state.fluffy_poser.active&&state.fluffy_poser.mapped&&draw.actor_reference==state.fluffy_poser.actor;
        if(!posed&&culled_clip(clip,translation))return;  // the sphere above holds every clip
        const Matrix4 character_mvp =
            MultiplyMatrices(view_projection, translation);
        if(posed){  // head channels
            const auto& poser=state.fluffy_poser;
            const VkDeviceSize at=VkDeviceSize(poser.slot)*poser.frame.size()*sizeof(GpuVertex),scene_offset=0;
            meshes.Scene();
            vkCmdPushConstants(command_buffer,state.pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(float)*character_mvp.size(),character_mvp.data());
            vkCmdBindVertexBuffers(command_buffer,0,1,&poser.buffer,&at);
            vkCmdDraw(command_buffer,draw.vertex_count,1,0,0);
            vkCmdBindVertexBuffers(command_buffer,0,1,&state.vertex_buffer,&scene_offset);
            return;
        }
        const auto frame = std::min(clip.frame_count - 1U,
            static_cast<std::uint32_t>((draw.active_clip=="faint"||!draw.animation_loop?std::min(draw.animation_time,clip.duration):std::fmod(own_idle&&draw.authored_idle_time>=0?draw.authored_idle_time:draw.animation_time, clip.duration)) /
                clip.duration * clip.frame_count));
        const std::uint32_t animated_first_vertex =
            clip.first_vertex + frame * draw.vertex_count;
        meshes.Draw(character_mvp, draw.vertex_count, animated_first_vertex);
    };
    HPVR_DRAW_GROUP(3);
    // InvisibleHarry below full Opacity goes to the translucent pass instead.
    const auto cloaked=[&state](std::size_t i){return state.sneak.loaded&&state.character_draws[i].player&&state.sneak_opacity<.999F;};
    for(std::size_t i=0;i<state.character_draws.size();++i)
        if(state.character_draws[i].opacity>=1&&/* translucent actors draw in the ghost pass */!cloaked(i)&&(state.map_id!=0?(!state.character_draws[i].flying||AsciiFold(state.character_draws[i].class_name)=="harrypotter.hedwig"):state.character_draws[i].actor_reference!=3148))draw_character(i);
    HPVR_DRAW_GROUP(4);
    for(const auto& bean:state.beans){
        bool collecting=false;  // one rule for the draw and the bench pickup log
        if(!PickupDrawable(bean,state.ending.active,state.challenge.props,state.frontend.progress,state.map_id,state.card_pickup,&collecting))continue;
        const float angle=collecting?state.card_pickup.angle():bean.kind==1?bean.yaw:state.bean_time*1.8F+bean.actor_reference;
        const float scale=collecting?state.card_pickup.scale():1.0F,c=std::cos(angle)*scale,s=std::sin(angle)*scale;
        auto p=BeanWorldPosition(bean);
        p[1]+=bean.kind==1||collecting?0:.06F*std::sin(angle*2);
        if(bean.kind==2||bean.kind==4)p[1]=CardRenderHeight(bean,p[1],scale);
        const Matrix4 model{c,0,-s,0,0,scale,0,0,s,0,c,0,p[0],p[1],p[2],1};
        if(culled(state.culling.beans,std::size_t(&bean-state.beans.data()),model))continue;
        const auto mvp=MultiplyMatrices(view_projection,model);
        const auto frame=std::min(bean.frames-1,static_cast<unsigned>(std::fmod(state.bean_time,bean.duration)/bean.duration*bean.frames));
        meshes.Draw(mvp,bean.count,bean.first+frame*bean.count);
    }
    // The beans a Tut1Gnome knocked out of Harry, on the row's own bean meshes.
    for(const auto& loose:state.loose_beans.beans())if(const auto* bean=LooseBeanMesh(state.beans,loose.id)){
        const float angle=loose.age*30000.F/65536.F*kTau,c=std::cos(angle),s=std::sin(angle);
        const Matrix4 model{c,0,-s,0,0,1,0,0,s,0,c,0,loose.position[0],loose.position[1],loose.position[2],1};
        const auto mvp=MultiplyMatrices(view_projection,model);
        meshes.Draw(mvp,bean->count,bean->first);
    }
    // Snapes_Office bean barrage: every spawned bean on its launch arc.
    if(state.ending.active)for(const auto& flight:state.ending.barrage.flights()){
        const auto mesh=state.ending.bean_mesh.find(flight.spawner);
        if(mesh==state.ending.bean_mesh.end()||mesh->second>=state.beans.size())continue;
        const auto& bean=state.beans[mesh->second];
        const auto mvp=MultiplyMatrices(view_projection,EndingBeanModel(state.ending,flight));
        meshes.Draw(mvp,bean.count,bean.first);
    }
    for(const auto& flight:state.pickup_flights){
        const float phase=std::clamp(flight.elapsed/flight.duration,0.0F,1.0F);
        std::array<float,3> destination{};
        for(unsigned axis=0;axis<3;++axis)destination[axis]=state.hud_transform[12+axis]+
            state.hud_transform[axis]*.98F+state.hud_transform[4+axis]*.74F;
        if(flight.kind==3)destination=state.last_player;
        const auto p=AddVector(flight.origin,ScaleVector(SubtractVector(destination,flight.origin),phase));
        const float angle=flight.angle+flight.elapsed*6;
        const float c=std::cos(angle),s=std::sin(angle);
        const Matrix4 model{c,0,-s,0,0,1,0,0,s,0,c,0,p[0],p[1],p[2],1};
        const auto mvp=MultiplyMatrices(view_projection,model);
        meshes.Draw(mvp,flight.count,flight.first);
    }
    for (const auto& child : state.children.actors) {
        if (!child.active) continue;
        const auto model = std::ranges::find_if(state.character_draws, [&](const auto& draw) {
            return (draw.child_template||!state.passing_zones.empty()) && draw.actor_reference == child.model_reference;
        });
        if (model == state.character_draws.end()) continue;
        const auto& clip = model->clips.at(child.pause > 0.0F ? "breathe" : "run");
        const float angle = child.yaw - model->base_yaw;
        const float c = std::cos(angle), s = std::sin(angle);
        const auto shift = SubtractVector(child.position, RotateYaw(model->base_origin, angle));
        const Matrix4 transform{
            c, 0.0F, -s, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F,
            s, 0.0F, c, 0.0F, shift[0], shift[1], shift[2], 1.0F};
        if(culled_clip(clip,transform))continue;
        const auto mvp = MultiplyMatrices(view_projection, transform);
        const auto frame = std::min(clip.frame_count-1U, static_cast<std::uint32_t>(
            std::fmod(child.age, clip.duration) / clip.duration * clip.frame_count));
        meshes.Draw(mvp, model->vertex_count, clip.first_vertex + frame * model->vertex_count);
    }
    bool mounted=(state.map_id==2||IsRemChaseMap(state.map_id)||IsFlyKeysMap(state.map_id))&&state.broom.active;
#if HPVR_ENABLE_QUIDDITCH_RUNTIME
    if(HasQuidditchMatch(state.map_id)&&state.quidditch.match)  // the rider of the two matches
        mounted=state.quidditch.match->harry_mode()!=quidditch::HarryMode::Parked&&state.quidditch.match->harry_mode()!=quidditch::HarryMode::Crashed;
#endif
    if(mounted&&!IsCutscenePlaying()&&state.broom_avatar_buffer){  // Lev2_RemChase and Lev5_FlyKeys
        const auto& avatar=state.broom_avatar;
        auto anchor=state.last_player;
        if(state.player_capsule_valid){anchor=state.player_capsule;anchor[1]+=kPlayerEyeHeightMeters;}
        const float angle=state.last_yaw+kTau*.5F,c=std::cos(angle),s=std::sin(angle);
        const Matrix4 model{c,0,-s,0,0,1,0,0,s,0,c,0,anchor[0],anchor[1],anchor[2],1};
        const auto mvp=MultiplyMatrices(view_projection,model);
        const auto frame=std::min(avatar.frame_count-1,static_cast<unsigned>(
            std::fmod(state.bean_time,avatar.duration)/avatar.duration*avatar.frame_count));
        meshes.Scene();
        vkCmdBindVertexBuffers(command_buffer,0,1,&state.broom_avatar_buffer,&offset);
        vkCmdPushConstants(command_buffer,state.pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(float)*mvp.size(),mvp.data());
        vkCmdDraw(command_buffer,avatar.vertex_count,1,frame*avatar.vertex_count,0);
        vkCmdBindVertexBuffers(command_buffer,0,1,&state.vertex_buffer,&offset);
    }
    if(state.map_id==kHogwartsReturnMapId)for(const auto& owl:state.hogwarts_return.owls){
        if(!owl.scroll_visible||ChallengeCollected(state.frontend.progress,owl.actor))continue;
        const auto p=owl.scroll;
        const Matrix4 model{1,0,0,0,0,1,0,0,0,0,1,0,p[0],p[1],p[2],1};
        const auto mvp=MultiplyMatrices(view_projection,model);
        meshes.Draw(mvp,state.return_scroll.count,state.return_scroll.first);
    }
    if(state.map_id==kHogwartsReturnMapId)for(const auto& candy:state.return_duel.crackers){
        if(!cracker::Active(candy))continue;
        const auto& visual=state.return_cracker;
        const char* name=candy.fuse<1.05F?"shake":candy.fuse<2?"swell":candy.phase==cracker::Phase::Ground?"hit":"flying";
        const auto& clip=visual.clips.at(name);
        const float time=std::fmod(std::string_view(name)=="swell"?std::max(0.F,2.F-candy.fuse)*2.F:candy.age,clip.duration);
        const auto frame=std::min(clip.frame_count-1,static_cast<unsigned>(time/clip.duration*clip.frame_count));
        const float angle=candy.phase==cracker::Phase::Flying?candy.age*8.F:0,c=std::cos(angle),s=std::sin(angle);
        const Matrix4 model{c,s,0,0,-s,c,0,0,0,0,1,0,candy.position[0],candy.position[1],candy.position[2],1};
        const auto mvp=MultiplyMatrices(view_projection,model);
        meshes.Draw(mvp,visual.count,clip.first_vertex+frame*visual.count);
    }
    const auto* apple_battle=state.map_id==kHogwartsReturnMapId?&state.hogwarts_return:state.lumos_peeves_loaded?&state.lumos_peeves:nullptr;
    if(apple_battle)for(const auto& apple:apple_battle->apples){
        if(!apple.active)continue;
        const float angle=apple.age*9.6F,c=std::cos(angle),s=std::sin(angle);
        const Matrix4 model{c,s,0,0,-s,c,0,0,0,0,1,0,apple.position[0],apple.position[1],apple.position[2],1};
        const auto mvp=MultiplyMatrices(view_projection,model);
        meshes.Draw(mvp,state.return_apple.count,state.return_apple.first);
    }
    // ThrownRemembrall (Show/Hide on IPRemembrall) and the bobbing Bludger mines.
    if(IsRemChaseMap(state.map_id)&&state.remchase.loaded){
        const auto& rc=state.remchase;
        const auto draw_visual=[&](const RemChaseVisual& visual,const remchase::Point& uu,float spin){
            if(!visual.count)return;
            const auto p=rc.frame.ToScene(uu);const float c=std::cos(spin),s=std::sin(spin);
            const Matrix4 model{c,0,-s,0,0,1,0,0,s,0,c,0,p[0],p[1],p[2],1};
            const auto mvp=MultiplyMatrices(view_projection,model);
            meshes.Draw(mvp,visual.count,visual.first);
        };
        if(rc.chase.remembrall_visible)draw_visual(rc.remembrall_mesh,rc.chase.remembrall_location,float(rc.clock*6.0));
        const auto bob=remchase::MineBob(rc.clock);
        for(const auto& mine:rc.chase.mines)
            draw_visual(rc.bludger_mesh,{mine.location[0]+bob[0],mine.location[1]+bob[1],mine.location[2]+bob[2]},0);
    }
    for(const auto& prop:state.fx_props.draws){  // thorns, fire seeds, debris, the flute
        const auto mvp=MultiplyMatrices(view_projection,prop.model);
        meshes.Draw(mvp,prop.mesh.count,prop.mesh.first);
    }
    HPVR_DRAW_GROUP(5);
    meshes.Scene();
    RecordMirrorComposite(command_buffer,view_projection,width,height);
    RecordSurfacePass(command_buffer,state.pipeline_layout,state.pipeline,state.vertex_buffer,state.surface_pass,
        state.doors,state.dark_lights,view_projection,map_lights,state.effects_clock.Seconds());
    meshes.Changed();
    meshes.Bind(state.ghost_pipeline);
    for(std::size_t i=0;i<state.character_draws.size();++i){
        const bool translucent=state.character_draws[i].opacity<1||cloaked(i); // Actor.Opacity (InvisHarry 0.4); cloaked InvisibleHarry
        if(!translucent&&!(state.map_id!=0?(state.character_draws[i].flying&&AsciiFold(state.character_draws[i].class_name)!="harrypotter.hedwig"):state.character_draws[i].actor_reference==3148))continue;
        auto actor_lights=no_dark_lights;
        const bool lumos_boss=state.lumos_peeves_loaded&&state.character_draws[i].actor_reference==state.lumos_peeves.metadata.peeves_actor;
        const bool boss=translucent||lumos_boss||(state.map_id==kHogwartsReturnMapId&&state.character_draws[i].actor_reference==state.hogwarts_return.metadata.peeves_actor);
        if(boss)actor_lights.position_radius[1][3]=-(cloaked(i)?state.sneak_opacity:state.character_draws[i].opacity<1?state.character_draws[i].opacity:
            peeves::Presentation((lumos_boss?state.lumos_peeves:state.hogwarts_return).battle.motion).opacity);
        vkCmdPushConstants(command_buffer,state.pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,
            sizeof(float)*16,sizeof(actor_lights),&actor_lights);
        if(!boss){draw_character(i);continue;}
        // Nearest surface only: without this his own back faces overpaint his face.
        meshes.Bind(state.ghost_prepass_pipeline);
        draw_character(i);
        meshes.Bind(state.ghost_equal_pipeline);
        draw_character(i);
        meshes.Bind(state.ghost_pipeline);
    }
    meshes.Scene();
    vkCmdPushConstants(command_buffer,state.pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,
        sizeof(float)*16,sizeof(no_dark_lights),&no_dark_lights);
}

void QuestScene::RecordFrontDraw(VkCommandBuffer command_buffer,const Matrix4& view_projection)const{
    const auto& state=*state_;
    const bool pinned=!state.frontend.Visible()&&state.frontend.debug_pinned&&!IsCutscenePlaying();
    if(!IsGpuReady()||!state.front_anchor_valid||(!state.frontend.Visible()&&!pinned))return;
    if(pinned||state.frontend.VrPanel()){
        DrawVrPanel(command_buffer,state.vr_panel,MultiplyMatrices(view_projection,state.front_transform));
        return;
    }
    const AuthoredDarkLightPush no_dark_lights{};
    vkCmdPushConstants(command_buffer, state.pipeline_layout, VK_SHADER_STAGE_VERTEX_BIT,
        sizeof(float) * 16, sizeof(no_dark_lights), &no_dark_lights);
    vkCmdBindDescriptorSets(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,state.pipeline_layout,0,1,&state.descriptor_set,1,&state.abyss_disabled_offset);
    constexpr VkDeviceSize offset=0;vkCmdBindVertexBuffers(command_buffer,0,1,&state.vertex_buffer,&offset);
        const auto found=state.front_draws.find(state.frontend.screen==FrontScreen::Credits?kCreditsPageKey:state.frontend.DrawKey());
        if(found==state.front_draws.end())return;
        vkCmdBindPipeline(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,state.frontend_pipeline);
        const auto mvp=MultiplyMatrices(view_projection,state.front_transform);
        vkCmdPushConstants(command_buffer,state.pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,
            0,sizeof(float)*mvp.size(),mvp.data());
        vkCmdDraw(command_buffer,found->second.count,1,found->second.first,0);
        if(state.frontend.screen==FrontScreen::Credits)DrawCreditsRoll(state.frontend,[&](const std::string& key,float y){
            const auto line=state.front_draws.find(key);if(line==state.front_draws.end())return;
            auto moved=mvp;for(std::size_t i=0;i<4;++i)moved[12+i]-=mvp[4+i]*y*.004375F;
            vkCmdPushConstants(command_buffer,state.pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(float)*moved.size(),moved.data());
            vkCmdDraw(command_buffer,line->second.count,1,line->second.first,0);
        });
        // lock tags, chapter progress, summary bars and digits.
        for(const auto& key:levels::LevelOverlayKeys(state.frontend)){
            const auto overlay=state.front_draws.find(key);
            if(overlay!=state.front_draws.end())vkCmdDraw(command_buffer,overlay->second.count,1,overlay->second.first,0);
        }
        if(state.frontend.screen==FrontScreen::Main&&state.notice_count){
            vkCmdBindVertexBuffers(command_buffer,0,1,&state.notice_buffer,&offset);
            vkCmdDraw(command_buffer,state.notice_count,1,0,0);
            vkCmdBindVertexBuffers(command_buffer,0,1,&state.vertex_buffer,&offset);
        }
        if(state.frontend.screen==FrontScreen::Pause||state.frontend.screen==FrontScreen::Report){
            const auto& p=state.frontend.progress;
            const auto bean_count=state.frontend.ReportValue(0);
            const auto draw=[&](const std::string& key){
                const auto value=state.front_draws.find(key);
                if(value!=state.front_draws.end())vkCmdDraw(command_buffer,value->second.count,1,value->second.first,0);
            };
            if(IsWalkingChallenge(state.map_id))draw("stars_"+std::to_string(std::min(p.challenge_stars,state.map_id==3?6U:8U)));
            for(unsigned house=0;house<4;++house)
                draw("report_sand_"+std::to_string(house)+"_"+std::to_string(std::min(256U,p.house_points[house]*256U/400U)));
            for(unsigned field=0;field<7;++field){
                auto value=field==0?static_cast<unsigned>(std::min<std::size_t>(campaign::kPointLimit,bean_count)):
                    state.frontend.ReportValue(field);
                unsigned place=0;
                do{draw("report_digit_"+std::to_string(field)+"_"+std::to_string(place++)+"_"+std::to_string(value%10));value/=10;}
                while(value&&place<7);
            }
        }
        if(state.frontend.screen==FrontScreen::Cards){
            for(const auto& key:state.frontend.FolioOverlayKeys()){
                const auto range=state.front_draws.find(key);
                if(range!=state.front_draws.end()&&range->second.count)vkCmdDraw(command_buffer,range->second.count,1,range->second.first,0);
            }
        }
}

void QuestScene::RecordHudDraw(VkCommandBuffer command_buffer,const Matrix4& view_projection)const{
    HPVR_DRAW_GROUP(8);
    const auto& state=*state_;
    if(!IsGpuReady()||state.frontend.Visible())return;
    RecordSubtitleDraw(command_buffer,view_projection); // also during cutscenes
    const bool cutscene=IsCutscenePlaying();
    if(cutscene&&state.house_point_hud.remaining<=0&&state.star_hud_time<=0)return;
    const AuthoredDarkLightPush no_dark_lights{};
    vkCmdPushConstants(command_buffer, state.pipeline_layout, VK_SHADER_STAGE_VERTEX_BIT,
        sizeof(float) * 16, sizeof(no_dark_lights), &no_dark_lights);
    const auto key=std::string(state.health_flash_time>0&&std::fmod(state.health_flash_time,.4F)<.2F?"hurt_":"health_")+std::to_string(state.frontend.progress.health);
    const auto found=state.front_draws.find(key);
    vkCmdBindPipeline(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,state.frontend_pipeline);
    vkCmdBindDescriptorSets(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,state.pipeline_layout,0,1,&state.descriptor_set,1,&state.abyss_disabled_offset);
    constexpr VkDeviceSize offset=0;vkCmdBindVertexBuffers(command_buffer,0,1,&state.vertex_buffer,&offset);
    const auto mvp=MultiplyMatrices(view_projection,state.hud_transform);
    vkCmdPushConstants(command_buffer,state.pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(float)*mvp.size(),mvp.data());
    if(!cutscene&&found!=state.front_draws.end())vkCmdDraw(command_buffer,found->second.count,1,found->second.first,0);
    if(state.house_point_hud.remaining>0){
        const auto draw=[&](const std::string& key){const auto range=state.front_draws.find(key);
            if(range!=state.front_draws.end())vkCmdDraw(command_buffer,range->second.count,1,range->second.first,0);};
        draw("house_points_badge");unsigned value=state.house_point_hud.Value(),place=0;
        const auto digits=std::to_string(value).size();
        do{draw("house_points_"+std::to_string(digits)+"_"+std::to_string(place++)+"_"+std::to_string(value%10));value/=10;}while(value);
    }
    if(state.star_hud_time>0&&state.house_point_hud.remaining<=0){
        const auto star=state.front_draws.find("star_pickup_"+std::to_string(std::min(99U,TotalStars(state.frontend.progress))));  // baseHarry.numStars
        if(star!=state.front_draws.end())vkCmdDraw(command_buffer,star->second.count,1,star->second.first,0);
    }
    if(cutscene)return;
    if((state.map_id==kHogwartsReturnMapId&&peeves::Active(state.hogwarts_return.battle.motion))||
       (state.lumos_peeves_loaded&&peeves::LumosBossTarget(state.lumos_peeves.battle))){  // HPHud enemy bar once BossTarget is set (attackHarry)
        const auto& hud_motion=(state.lumos_peeves_loaded?state.lumos_peeves:state.hogwarts_return).battle.motion;
        const auto bar=state.front_draws.find("peeves_health_"+
            std::to_string(std::min(peeves::kMaximumHits,hud_motion.hits_left)));
        if(bar!=state.front_draws.end())vkCmdDraw(command_buffer,bar->second.count,1,bar->second.first,0);
    }
    if(state.map_id==kHogwartsReturnMapId&&state.return_duel.motion.phase!=malfoy::Phase::Idle&&
       state.return_duel.motion.phase!=malfoy::Phase::Lost&&
       state.return_duel.motion.phase!=malfoy::Phase::Complete){
        const auto remaining=3U-std::min(3U,state.return_duel.motion.hits);
        const auto bar=state.front_draws.find("malfoy_health_"+std::to_string(remaining));
        if(bar!=state.front_draws.end())vkCmdDraw(command_buffer,bar->second.count,1,bar->second.first,0);
    }
    // BroomDraco.GetHealth on the MalfoyHead bar while BossTarget is set
    // (GamePlay begin sets it; GameBump.BeginState and GameWon clear it; GameLost keeps it).
    if(IsRemChaseMap(state.map_id)&&state.remchase.loaded&&remchase::DracoBarVisible(state.remchase.chase)){
        const auto px=remchase::DracoBarPixels(remchase::DracoHealth(state.remchase.chase,state.remchase.metadata));
        const auto bar=state.front_draws.find("draco_chase_health_"+std::to_string(px));
        if(bar!=state.front_draws.end())vkCmdDraw(command_buffer,bar->second.count,1,bar->second.first,0);
    }
    if(IsRemChaseMap(state.map_id)&&!state.remchase.popup.empty()){  // QuidHud basewarning popup
        const auto popup=state.front_draws.find("popup_"+state.remchase.popup);
        if(popup!=state.front_draws.end())vkCmdDraw(command_buffer,popup->second.count,1,popup->second.first,0);
    }
    // HPHud.DrawFluffyEnemyHealth while BossTarget is Fluffy (BossEncounterTrigger until the win).
    if(HasFluffyBoss(state.map_id)&&state.fluffy_control.hud_visible&&state.frontend.assets.has_fluffy_art)
        for(unsigned slot=0;slot<fluffy::kHeads;++slot){const auto& bar=state.fluffy_control.hud[slot];
            for(const auto& key:{FluffyBarEmptyKey(slot),FluffyBarKey(slot,bar.asleep,FluffyBarPixels(bar.fill,state.frontend.assets.fluffy_bar_size))}){
                const auto range=state.front_draws.find(key);
                if(range!=state.front_draws.end())vkCmdDraw(command_buffer,range->second.count,1,range->second.first,0);}}
    {   // hoop, countdown, catch, boss and seed elements of this row
        std::vector<std::string> keys;CollectLevelHud(keys);
        for(const auto& name:keys)if(const auto range=state.front_draws.find(name);range!=state.front_draws.end())
            vkCmdDraw(command_buffer,range->second.count,1,range->second.first,0);
    }
    if(state.bean_hud_time>0){
        const auto bean_count=state.frontend.ReportValue(0);
        const auto beans=state.front_draws.find("hud_"+std::to_string(std::min<std::size_t>(512,bean_count)));
        if(beans!=state.front_draws.end())vkCmdDraw(command_buffer,beans->second.count,1,beans->second.first,0);
    }
    if(state.map_id==0&&state.frontend.progress.quest_stage==20){
        const auto lesson=state.front_draws.find("lesson_"+std::to_string(state.frontend.progress.lesson_passes)+(CanCast()?"_ready":"_wait"));
        if(lesson!=state.front_draws.end())vkCmdDraw(command_buffer,lesson->second.count,1,lesson->second.first,0);
    }
    if(state.frontend.vr.voice_cast&&state.frontend.vr.voice_hints&&state.basic_cast.charging&&state.wand_lock_valid&&
       state.death_time<0){
        const auto status=state.voice_repeat.pending?VoiceCastStatus::AwaitingNewTarget:static_cast<VoiceCastStatus>(state.voice_status);
        const auto spoken=VoiceSpellForGesture(ActiveGestureSpell());
        const auto label=state.front_draws.find(status==VoiceCastStatus::Listening&&spoken?
            "voice_say_"+std::string(VoiceKeyword(*spoken)):"voice_aim_"+std::to_string(static_cast<unsigned>(status)));
        const auto placement=PlaceVoiceHint(state.aim_minimum,state.aim_maximum,state.last_player);
        if(label!=state.front_draws.end()&&label->second.count&&placement.valid){
            const auto& right=placement.right;
            const auto& center=placement.center;
            const Matrix4 world{right[0],right[1],right[2],0,placement.up[0],placement.up[1],placement.up[2],0,
                placement.normal[0],placement.normal[1],placement.normal[2],0,center[0],center[1],center[2],1};
            const auto label_mvp=MultiplyMatrices(view_projection,world);
            // One prebuilt text draw while aiming; world depth prevents text
            // showing through walls and it is outside the reflection input.
            vkCmdBindPipeline(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,state.pipeline);
            vkCmdPushConstants(command_buffer,state.pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,0,
                sizeof(float)*label_mvp.size(),label_mvp.data());
            vkCmdDraw(command_buffer,label->second.count,1,label->second.first,0);
            vkCmdBindPipeline(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,state.frontend_pipeline);
        }
    }
}

#include "quest_screen_fade.inl"
void QuestScene::RecordDeathFade(VkCommandBuffer command_buffer)const{
    const auto& s=*state_;if(!IsGpuReady())return;
    const auto fade=ScreenFade();
    if(fade[3]<=0)return;
    vkCmdBindPipeline(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,s.death_pipeline);
    constexpr VkDeviceSize offset=0;vkCmdBindVertexBuffers(command_buffer,0,1,&s.guide_vertex_buffer,&offset);
    const Matrix4 clip{2,0,0,0,0,2,0,0,0,0,1,0,-1,0,0,1};
    const WandPushConstants push{clip,fade};
    vkCmdPushConstants(command_buffer,s.wand_pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
    vkCmdDraw(command_buffer,6,1,0,0);
}
void QuestScene::RecordWandDraw(
    const VkCommandBuffer command_buffer,
    const std::uint32_t width,
    const std::uint32_t height,
    const std::array<float, 16>& wand_mvp,
    const std::array<float, 4>& color_multiplier) const {
    const State& state = *state_;
    if (!IsGpuReady() || FlownOnBroom(state.map_id) || (state.map_id==kHogwartsReturnMapId&&ReturnCarrying(state.return_duel))||
        (HasFluffyBoss(state.map_id)&&state.fluffy_control.wand_hidden&&state.fx_props.Find("flutemesh").count)) {  // the flute replaces the wand
        return;
    }
    VkViewport viewport{};
    viewport.y = static_cast<float>(height);
    viewport.width = static_cast<float>(width);
    viewport.height = -static_cast<float>(height);
    viewport.minDepth = 0.0F;
    viewport.maxDepth = 1.0F;
    VkRect2D scissor{};
    scissor.extent = {width, height};
    vkCmdSetViewport(command_buffer, 0, 1, &viewport);
    vkCmdSetScissor(command_buffer, 0, 1, &scissor);
    vkCmdBindPipeline(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                      state.wand_pipeline);
    constexpr VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(command_buffer, 0, 1,
                           &state.wand_vertex_buffer, &offset);
    WandPushConstants push{wand_mvp, color_multiplier};
    if(state.sneak.loaded&&state.sneak_hand_alpha<.999F){  // under the invisibility cloak
        push.color_multiplier[3]*=std::clamp(state.sneak_hand_alpha,0.0F,1.0F);
        vkCmdPushConstants(command_buffer,state.wand_pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
        for(const auto pipeline:{state.wand_cloak_depth,state.wand_cloak_pipeline}){
            vkCmdBindPipeline(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);
            vkCmdDraw(command_buffer,static_cast<std::uint32_t>(state.wand_vertices.size()),1,0,0);
        }
        return;
    }
    vkCmdPushConstants(command_buffer, state.wand_pipeline_layout,
                       VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push), &push);
    vkCmdDraw(command_buffer,
              static_cast<std::uint32_t>(state.wand_vertices.size()), 1, 0, 0);
}

void QuestScene::RecordGestureGuideDraw(
    const VkCommandBuffer command_buffer,
    const std::uint32_t width,
    const std::uint32_t height,
    const std::array<float, 16>& view_projection,
    const GestureGuide& guide) const {
    const State& state = *state_;
    if (!IsGpuReady() || !guide.visible ||
        (guide.template_points.size() < 2&&guide.trail_points.size()<2)) return;
    VkViewport viewport{};
    viewport.y = static_cast<float>(height);
    viewport.width = static_cast<float>(width);
    viewport.height = -static_cast<float>(height);
    viewport.minDepth = 0.0F;
    viewport.maxDepth = 1.0F;
    VkRect2D scissor{};
    scissor.extent = {width, height};
    vkCmdSetViewport(command_buffer, 0, 1, &viewport);
    vkCmdSetScissor(command_buffer, 0, 1, &scissor);
    vkCmdBindPipeline(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                      state.wand_pipeline);
    constexpr VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(command_buffer, 0, 1,
                           &state.guide_vertex_buffer, &offset);

    const auto record_polyline = [&](
        const std::vector<std::array<float, 3>>& points,
        const float ribbon_width,
        const float normal_offset,
        const std::array<float, 4>& color) {
        for (std::size_t index = 1; index < points.size(); ++index) {
            Matrix4 model{};
            if (!BuildRibbonModel(points[index - 1], points[index],
                                  guide.plane_normal, ribbon_width,
                                  normal_offset, &model)) continue;
            const WandPushConstants push{
                MultiplyMatrices(view_projection, model), color};
            vkCmdPushConstants(command_buffer, state.wand_pipeline_layout,
                               VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push),
                               &push);
            vkCmdDraw(command_buffer,
                      static_cast<std::uint32_t>(kGuideQuad.size()), 1, 0, 0);
        }
    };
    // SpellShape_Incend fades to (44,34,221); the other runes keep the cyan guide.
    record_polyline(guide.template_points, kTemplateRibbonWidthMeters, 0.0F,
                    ActiveGestureSpell()==GestureSpell::Incendio?std::array<float,4>{0.55F, 0.43F, 2.8F, 1.0F}:
                    std::array<float,4>{0.15F, 1.8F, 2.8F, 1.0F});
    std::array<float, 4> trail_color{2.8F, 1.0F, 0.15F, 1.0F};
    if (guide.trail_state == GestureVisualState::Accepted) {
        trail_color = {0.25F, 3.0F, 0.45F, 1.0F};
    } else if (guide.trail_state == GestureVisualState::Rejected) {
        trail_color = {3.0F, 0.25F, 0.25F, 1.0F};
    } else if (guide.trail_state == GestureVisualState::Canceled) {
        trail_color = {2.4F, 0.9F, 0.15F, 1.0F};
    }
    record_polyline(guide.trail_points, kTrailRibbonWidthMeters, 0.0F,
                    trail_color);
    if(state.feather_texture_layer&&ActiveGestureSpell()==GestureSpell::Wingardium&&!guide.trail_points.empty()){
        vkCmdBindPipeline(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,state.particle_pipeline);
        vkCmdBindDescriptorSets(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,state.particle_pipeline_layout,
            0,1,&state.descriptor_set,1,&state.abyss_disabled_offset);
        vkCmdBindVertexBuffers(command_buffer,0,1,&state.particle_vertex_buffer,&offset);
        const float time=state.effects_clock.Seconds();
        for(unsigned i=0;i<16;++i){
            const float age=std::fmod(time+float(i)*.09375F,1.5F),phase=float(i)*2.39996F;
            const auto index=guide.trail_points.size()-1-std::min<std::size_t>(i/2,guide.trail_points.size()-1);
            auto center=guide.trail_points[index];
            center=AddVector(center,{.055F*age*std::sin(phase+time),-.045F*age,.045F*age*std::cos(phase+time)});
            const std::array<float,3> up{.5F*std::sin(time*2+phase),1,0};
            Matrix4 model{};const float size=.035F+.035F*std::sin(phase)*std::sin(phase);
            if(!BuildRibbonModel(AddVector(center,ScaleVector(up,-size*.5F)),AddVector(center,ScaleVector(up,size*.5F)),guide.plane_normal,size,0,&model))continue;
            const ParticlePushConstants push{MultiplyMatrices(view_projection,model),{1,1,1,.7F*(1-age/1.5F)},state.feather_texture_layer,{}, {0,0,1,1}};
            vkCmdPushConstants(command_buffer,state.particle_pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
            vkCmdDraw(command_buffer,static_cast<unsigned>(kParticleQuad.size()),1,0,0);
        }
    }
}

std::array<float,2> QuestScene::TakeHaptic(){
    const auto pulse=haptics::Take(state_->haptic);
    return {pulse.amplitude,pulse.seconds};
}
void QuestScene::RecordSpellDraw(
    const VkCommandBuffer command_buffer,
    const std::uint32_t width,
    const std::uint32_t height,
    const std::array<float, 16>& view_projection,bool uploaded) const {
    HPVR_DRAW_GROUP(7);
    const State& state = *state_;
    const float effect_seconds = state.effects_clock.Seconds();
    if (!state.frontend.WorldVisible() || !IsGpuReady() || WorldFullyCovered() ||
        (!state.broom.active && state.flames.empty() && state.glows.empty() && state.ambient_emitters.empty() && state.lock_emitters.empty() &&
         !state.charms.held_block && !state.basic_cast.charging && !state.basic_cast.flying &&
         !state.projectile.flying &&
         !state.projectile.impacting &&
         !state.lumos.active &&  // Lumos projectile
         !(state.world_fx.draw_enabled&&state.particle_fx_gpu.ready()))) return;
    VkViewport viewport{};
    viewport.y = static_cast<float>(height);
    viewport.width = static_cast<float>(width);
    viewport.height = -static_cast<float>(height);
    viewport.minDepth = 0.0F;
    viewport.maxDepth = 1.0F;
    VkRect2D scissor{};
    scissor.extent = {width, height};
    vkCmdSetViewport(command_buffer, 0, 1, &viewport);
    vkCmdSetScissor(command_buffer, 0, 1, &scissor);
    constexpr VkDeviceSize offset = 0;

    // TorchFire02 is an additive sprite emitter in the retail package.  Draw
    // several staggered crossed sprites from its owned PotFire08 texture
    // instead of approximating the flame with solid ribbon segments.
    vkCmdBindPipeline(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                      state.particle_pipeline);
    vkCmdBindDescriptorSets(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            state.particle_pipeline_layout, 0, 1,
                            &state.descriptor_set, 1, &state.abyss_disabled_offset);
    vkCmdBindVertexBuffers(command_buffer, 0, 1,
                           &state.particle_vertex_buffer, &offset);
    constexpr std::size_t kParticlesPerEmitter = 5;
    // Both eyes build the same vertices. Once the first eye is submitted the GPU may be reading them, so the second
    // build goes to ordinary memory.
    ParticleGpuVertex* repeat=nullptr;
    if(uploaded){
        const std::size_t largest=std::max<std::size_t>({state.candle_particle_capacity,state.particle_fx_gpu.vertex_capacity,
            kBroomHoopVertexCapacity,kMaximumOriginalSpellParticles*6});
        if(state.particle_repeat.size()<largest)state.particle_repeat.resize(largest);
        repeat=state.particle_repeat.data();
    }
    const auto upload=[&](void* mapped){return repeat&&mapped?repeat:static_cast<ParticleGpuVertex*>(mapped);};
    auto* candle_output=upload(state.candle_particle_mapped);
    std::uint32_t candle_vertices=0;
    const std::array<float,3> effect_head{state.effect_view_transform[12],state.effect_view_transform[13],state.effect_view_transform[14]};
    const auto append_sprite=[&](const std::array<float,3>& center,float size,
        const std::array<float,4>& color,bool core,bool whole_texture=false){
        if(!candle_output||candle_vertices+6>state.candle_particle_capacity)return;
        const std::array<float,3> up{state.effect_view_transform[4],state.effect_view_transform[5],state.effect_view_transform[6]};
        const std::array<float,3> normal{state.effect_view_transform[8],state.effect_view_transform[9],state.effect_view_transform[10]};
        Matrix4 model{};
        if(!BuildRibbonModel(AddVector(center,ScaleVector(up,-size*.5F)),
            AddVector(center,ScaleVector(up,size*.5F)),normal,size,0,&model))return;
        for(const auto& v:kParticleQuad){
            ParticleGpuVertex out=v;
            for(unsigned axis=0;axis<3;++axis)out.position[axis]=model[axis]*v.position[0]+model[4+axis]*v.position[1]+
                model[8+axis]*v.position[2]+model[12+axis];
            out.texture_uv[0]=(core?.501953125F:.001953125F)+v.texture_uv[0]*.49609375F;
            out.texture_uv[1]=.501953125F+v.texture_uv[1]*.49609375F;
            if(whole_texture)std::copy_n(v.texture_uv,2,out.texture_uv);
            std::copy(color.begin(),color.end(),out.color);
            candle_output[candle_vertices++]=out;
        }
    };
    // Preview rows batch their torch quads into the candle buffer:
    // one draw instead of 10 per torch (the buffer cap is above every row's torch count).
    std::vector<std::uint32_t> torch_keep;
    const bool batch_torches=state.culling.preview_row&&candle_output;
    if(batch_torches)(void)perf::SelectTorchFlames(state.culling.flame_positions,state.culling.flame_scales,effect_head,
        perf::kQuest3Budget.torch_flames,perf::kTorchCullMeters,torch_keep);
    for (const auto& flame : state.flames) {
        const bool candle=flame.scale<.5F;
        if(!candle&&batch_torches&&!std::ranges::binary_search(torch_keep,static_cast<std::uint32_t>(&flame-state.flames.data())))continue;
        if(flame.sprite_m>0){  // Engine.Light CandleF: one camera sprite, the texture holds core and corona
            const auto delta=SubtractVector(flame.position,effect_head);
            if(DotVector(delta,delta)<60*60)append_sprite(flame.position,flame.sprite_m,{1,1,1,1},true);
            continue;
        }
        if(candle){
            // Use the shared head, never a per-eye list: both command buffers
            // consume the same mapped batch. GPU clipping handles the frustum.
            const auto delta=SubtractVector(flame.position,effect_head);
            if(DotVector(delta,delta)>28*28)continue;
            const float pulse=.94F+.06F*std::sin(effect_seconds*4.2F+flame.phase);
            auto center=flame.position;center[1]+=.025F;
            append_sprite(center,.44F*pulse,{1.0F,.78F,.25F,.40F},false);
            append_sprite(center,.095F,{1.6F,1.35F,.78F,.95F},true);
            continue;
        }
        const auto particles=candle?2U:kParticlesPerEmitter;
        for (std::size_t particle_index = 0;
             particle_index < particles; ++particle_index) {
            const float seed = static_cast<float>(particle_index) /
                               static_cast<float>(particles);
            const float age = std::fmod(
                effect_seconds * 0.92F + seed +
                    flame.phase * 0.013F,
                1.0F);
            const float life_fade = std::sin(age * 0.5F * kTau);
            const float lateral = std::sin(
                effect_seconds * 8.0F + flame.phase +
                static_cast<float>(particle_index) * 2.17F);
            const float size = (0.15F + 0.13F * age) * flame.scale;
            std::array<float, 3> center{
                flame.position[0] + (candle?0:lateral * 0.024F * flame.scale),
                flame.position[1] + (candle?size*.5F:age * 0.20F * flame.scale),
                flame.position[2] + (candle?0:std::cos(lateral + flame.phase) *
                                        0.012F * flame.scale)};
            const float blown = age / 0.92F;  // seconds since this sprite's birth
            for (unsigned axis = 0; axis < 3; ++axis) center[axis] += flame.wind[axis] * 0.5F * blown * blown;
            const std::array<float, 3> start{
                center[0], center[1] - size * 0.5F, center[2]};
            const std::array<float, 3> end{
                center[0], center[1] + size * 0.5F, center[2]};
            constexpr std::array<std::array<float, 3>, 2> normals{{
                {1.0F, 0.0F, 0.0F},
                {0.0F, 0.0F, 1.0F},
            }};
            for (const auto& normal : normals) {
                Matrix4 model{};
                if (!BuildRibbonModel(start, end, normal, size, 0.0F,
                                      &model)) continue;
                if(batch_torches){  // the same quad with its tint and uv rect baked per vertex
                    if(candle_vertices+kParticleQuad.size()>state.candle_particle_capacity)continue;
                    const float tint[4]{1.42F,1.02F,0.72F,(0.26F+0.74F*life_fade)*0.72F};
                    for(const auto& v:kParticleQuad){
                        ParticleGpuVertex out=v;
                        for(unsigned axis=0;axis<3;++axis)out.position[axis]=model[axis]*v.position[0]+model[4+axis]*v.position[1]+
                            model[8+axis]*v.position[2]+model[12+axis];
                        for(unsigned axis=0;axis<2;++axis)out.texture_uv[axis]=.001953125F+v.texture_uv[axis]*.49609375F;
                        for(unsigned channel=0;channel<4;++channel)out.color[channel]=tint[channel]*v.color[channel];
                        candle_output[candle_vertices++]=out;
                    }
                    continue;
                }
                const ParticlePushConstants push{
                    MultiplyMatrices(view_projection, model),
                    {1.42F, 1.02F, 0.72F,
                     (0.26F + 0.74F * life_fade) * 0.72F},
                    state.fire_texture_layer,{}, {.001953125F,.001953125F,.49609375F,.49609375F}};
                vkCmdPushConstants(command_buffer,
                                   state.particle_pipeline_layout,
                                   VK_SHADER_STAGE_VERTEX_BIT, 0,
                                   sizeof(push), &push);
                vkCmdDraw(command_buffer,
                          static_cast<std::uint32_t>(kParticleQuad.size()),
                          1, 0, 0);
            }
        }
    }

    std::array<AmbientParticle,ambient::kMaximumAmbientEmitters*ambient::kMaximumAmbientParticlesPerEmitter> ambient_particles{};
    const auto ambient_count=BuildAmbientParticles(state.ambient_emitters,effect_seconds,effect_head,
        ambient_particles.data(),ambient_particles.size());
    for(std::size_t i=0;i<ambient_count;++i){const auto& p=ambient_particles[i];append_sprite(p.position,p.size_m,p.color,false);}
    // Spikes, crab fire, fire seeds and Voldemort's bolts: TickGameplayVisuals (retail particle classes) + fx_props meshes.
    if(candle_vertices){
        const ParticlePushConstants push{view_projection,{1,1,1,1},state.fire_texture_layer,{},
            {0,0,1,1}};
        vkCmdPushConstants(command_buffer,state.particle_pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
        vkCmdBindVertexBuffers(command_buffer,0,1,&state.candle_particle_buffer,&offset);
        vkCmdDraw(command_buffer,candle_vertices,1,0,0);
        vkCmdBindVertexBuffers(command_buffer,0,1,&state.particle_vertex_buffer,&offset);
    }
    // Generic ParticleFX emitters, spawn bursts and TriggerLight
    // glows (world_fx simulation) with their own textures and blend modes.
    RecordParticleFx(state.particle_fx_gpu,command_buffer,state.world_fx,state.effect_view_transform,view_projection,
        state.particle_pipeline_layout,state.particle_pipeline,state.particle_vertex_buffer,repeat);
    if(!state.lock_emitters.empty()){
        auto emitters=state.lock_emitters;
        for(auto& e:emitters){
            e.enabled=e.enabled&&!ChallengeActivated(state.frontend.progress,e.actor_reference);
            if(const auto attached=state.charms.prop_attachments.find(e.actor_reference);attached!=state.charms.prop_attachments.end())
                for(const auto& door:state.doors)if(door.actor_reference==attached->second){
                    e.position=AddVector(e.position,SubtractVector(MoverPoint(door,door.pivot),door.pivot));break;
                }
        }
        const auto first=candle_vertices;
        const auto count=BuildAmbientParticles(emitters,effect_seconds,effect_head,ambient_particles.data(),ambient_particles.size());
        for(std::size_t i=0;i<count;++i){const auto& p=ambient_particles[i];append_sprite(p.position,p.size_m,p.color,false,true);}
        if(candle_vertices>first){
            const ParticlePushConstants push{view_projection,{1,1,1,1},state.lock_texture_layer,{}, {0,0,1,1}};
            vkCmdPushConstants(command_buffer,state.particle_pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
            vkCmdBindVertexBuffers(command_buffer,0,1,&state.candle_particle_buffer,&offset);
            vkCmdDraw(command_buffer,candle_vertices-first,1,first,0);
            vkCmdBindVertexBuffers(command_buffer,0,1,&state.particle_vertex_buffer,&offset);
        }
    }
    if(state.snail_texture_layer)for(const auto& trail:state.grounds.trails){
        Matrix4 model{};
        if(!BuildRibbonModel(AddVector(trail.position,{0,0,-.2F}),AddVector(trail.position,{0,0,.2F}),{0,1,0},.4F,0,&model))continue;
        const ParticlePushConstants push{MultiplyMatrices(view_projection,model),{.025F,.39F,1.F,std::min(1.F,trail.remaining*3)},state.snail_texture_layer,{}, {0,0,1,1}};
        vkCmdPushConstants(command_buffer,state.particle_pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
        vkCmdDraw(command_buffer,static_cast<std::uint32_t>(kParticleQuad.size()),1,0,0);
    }
    if(state.feather_texture_layer&&state.charms.held_block){
        const auto block=state.charms.blocks.find(state.charms.held_block);
        if(block!=state.charms.blocks.end()){
            AmbientParticleEmitter feathers;feathers.actor_reference=state.charms.held_block;
            feathers.position=AddVector(ScaleVector(AddVector(block->second.minimum,block->second.maximum),.5F),block->second.offset);
            feathers.radial=true;feathers.source_width_m=.2F;feathers.source_height_m=.2F;feathers.source_depth_m=.2F;
            feathers.speed_mps=.6F;feathers.lifetime=1;feathers.lifetime_range=1;
            feathers.size_m=.12F;feathers.size_range_m=.12F;feathers.size_end_scale=0;feathers.rate=20;
            const auto first=candle_vertices;
            const auto count=BuildAmbientParticles({feathers},effect_seconds,effect_head,ambient_particles.data(),16);
            for(std::size_t i=0;i<count;++i){const auto& p=ambient_particles[i];append_sprite(p.position,p.size_m,p.color,false,true);}
            const auto path=SubtractVector(feathers.position,state.charms.wand_tip);
            const float length=std::sqrt(DotVector(path,path));
            if(length>.05F)for(unsigned i=0;i<32;++i){
                const float phase=std::fmod(effect_seconds*2.8F/std::max(.5F,length)+float(i)/32.0F,1.0F);
                auto position=AddVector(state.charms.wand_tip,ScaleVector(path,phase));
                const float flutter=std::sin(phase*kTau)*.055F;
                position[0]+=flutter*std::sin(float(i)*2.4F+effect_seconds*5);
                position[1]+=flutter*std::cos(float(i)*1.7F+effect_seconds*4);
                append_sprite(position,.09F+.05F*std::sin(phase*kTau*.5F),{1,1,1,.85F},false,true);
            }
            if(candle_vertices>first){
                const ParticlePushConstants push{view_projection,{1,1,1,1},state.feather_texture_layer,{}, {0,0,1,1}};
                vkCmdPushConstants(command_buffer,state.particle_pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
                vkCmdBindVertexBuffers(command_buffer,0,1,&state.candle_particle_buffer,&offset);
                vkCmdDraw(command_buffer,candle_vertices-first,1,first,0);
                vkCmdBindVertexBuffers(command_buffer,0,1,&state.particle_vertex_buffer,&offset);
            }
        }
    }
    // One batched, animated original-texture emitter; same placement for both eyes.
    if(state.map_id==2&&(state.broom.active||(state.broom.phase==0&&state.intro_cutscene.playing)||!state.broom.vanishing.empty())&&state.broom_particle_mapped){  // intro, vanishing
        const auto count=BuildBroomHoopVertices(state.broom,state.broom_visuals,state.broom.seconds,state.effect_view_transform,
            upload(state.broom_particle_mapped),kBroomHoopVertexCapacity);
        const ParticlePushConstants push{view_projection,{1,1,1,1},state.broom_visuals.texture_layer,{}, {0,0,1,1}};
        vkCmdPushConstants(command_buffer,state.particle_pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
        vkCmdBindVertexBuffers(command_buffer,0,1,&state.broom_particle_buffer,&offset);
        vkCmdDraw(command_buffer,static_cast<std::uint32_t>(count),1,0,0);
        vkCmdBindVertexBuffers(command_buffer,0,1,&state.particle_vertex_buffer,&offset);
    }
#if HPVR_ENABLE_QUIDDITCH_RUNTIME
    // Snitch BroomHoopTrail: the laid hoop and the one glowing out,
    // with the lesson's Ring1..Ring5 particles (stage from the referee).
    const bool match_hoops=HasQuidditchMatch(state.map_id)&&state.quidditch.match&&state.quidditch.metadata;
    if((match_hoops||IsFlyKeysMap(state.map_id))&&state.broom_particle_mapped){  // the FlyingKey trail
        const auto hoops=match_hoops?quidditch::CollectHoopTrailDraws(*state.quidditch.match,state.quidditch.frame,state.quidditch.metadata->hoop_fade_seconds):
            CollectFlyKeysHoops(state.flykeys);
        const auto count=hoops.empty()?0:BuildQuidditchHoopVertices(hoops,state.broom_visuals,
            match_hoops?static_cast<float>(state.quidditch.match->level_time()):state.flykeys.game.play_time,
            state.effect_view_transform,upload(state.broom_particle_mapped),kBroomHoopVertexCapacity);
        if(count){
            const ParticlePushConstants push{view_projection,{1,1,1,1},state.broom_visuals.texture_layer,{}, {0,0,1,1}};
            vkCmdPushConstants(command_buffer,state.particle_pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
            vkCmdBindVertexBuffers(command_buffer,0,1,&state.broom_particle_buffer,&offset);
            vkCmdDraw(command_buffer,static_cast<std::uint32_t>(count),1,0,0);
            vkCmdBindVertexBuffers(command_buffer,0,1,&state.particle_vertex_buffer,&offset);
        }
    }
#endif
    // Keep ordinary depth testing so walls still occlude the target; the whole
    // marker plane is in front of the object's bounds instead of inside it.
    if(state.basic_cast.charging&&state.aim_actor>0&&state.target_marker.valid()){
        const auto active_spell=static_cast<unsigned>(ActiveGestureSpell());
        const auto spell=active_spell&&active_spell<=state.charms_markers.size()&&state.charms_markers[active_spell-1].valid()?active_spell:0U;
        const auto& marker=spell?state.charms_markers[spell-1]:state.target_marker;
        std::uint32_t marker_first=static_cast<std::uint32_t>(kParticleQuad.size());
        if(spell)marker_first+=static_cast<std::uint32_t>(state.target_marker.vertices.size());
        for(unsigned earlier=1;earlier<spell;++earlier)marker_first+=static_cast<std::uint32_t>(state.charms_markers[earlier-1].vertices.size());
        const auto placement=PlaceTargetMarker(state.aim_minimum,state.aim_maximum,state.last_player);
        Matrix4 model{};
        if(placement.valid&&BuildRibbonModel(
            AddVector(placement.center,ScaleVector(placement.up,-placement.size*.5F)),
            AddVector(placement.center,ScaleVector(placement.up,placement.size*.5F)),
            placement.normal,placement.size,0,&model)){
            const ParticlePushConstants push{MultiplyMatrices(view_projection,model),
                // SpellShape_Incend fades to (44,34,221) on blue smoke, SpellShape_Lumos is a CandleF flame.
                spell==3?std::array<float,4>{.9F,.8F,2.4F,.9F}:spell==4?std::array<float,4>{2.2F,1.6F,.6F,.9F}:
                    std::array<float,4>{1.8F,1.65F,1.5F,.9F},state.target_marker_texture_layer};
            vkCmdPushConstants(command_buffer,state.particle_pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
            vkCmdDraw(command_buffer,static_cast<std::uint32_t>(kTargetMarkerVerticesPerFrame),1,
                marker_first+marker.first_vertex(effect_seconds),0);
        }
    }
    if((state.projectile.flying||state.projectile.impacting)&&state.spell_particle_mapped&&
        !PresentsSpell(state.gameplay_visuals,state.projectile.spell)){  // Alohomora / Wingardium: their own classes
        const auto& cast=state.projectile;
        const float speed=SpellSpeedMetersPerSecond(cast.spell);
        const float flight=cast.terminal_distance_m/speed;
        const float elapsed=cast.flying?cast.distance_m/speed:flight+cast.impact_seconds;
        // Golden Lumos_fly / Lumos_hit for a spelllumas projectile.
        const auto particles=state.lumos.projectile?LumosProjectileParticles(state.lumos,cast):
            BuildOriginalSpellParticles(cast.origin,cast.direction,elapsed,flight,cast.impacting&&cast.hit_effects,
            cast.target.serial,SpellParticleStyle(cast.spell));
        auto* output=upload(state.spell_particle_mapped);unsigned count=0;
        for(const auto& p:particles){
            if(count+6>kMaximumOriginalSpellParticles*6)break;
            std::array<float,3> normal{},right{},up{};
            if(!NormalizeVector(SubtractVector(state.last_player,p.center),&normal))continue;
            if(!NormalizeVector(CrossVector({0,1,0},normal),&right))right={1,0,0};
            up=CrossVector(normal,right);
            const auto rotated_right=AddVector(ScaleVector(right,std::cos(p.rotation)),ScaleVector(up,std::sin(p.rotation)));
            const auto rotated_up=SubtractVector(ScaleVector(up,std::cos(p.rotation)),ScaleVector(right,std::sin(p.rotation)));
            for(const auto& uv:std::array<std::array<float,2>,6>{{{0,0},{0,1},{1,1},{0,0},{1,1},{1,0}}}){
                const auto pos=AddVector(p.center,AddVector(ScaleVector(rotated_right,(uv[0]-.5F)*p.size),ScaleVector(rotated_up,(.5F-uv[1])*p.size)));
                output[count++]={{pos[0],pos[1],pos[2]},{uv[0],uv[1]},{p.color[0],p.color[1],p.color[2],p.color[3]}};
            }
        }
        const ParticlePushConstants push{view_projection,{1,1,1,1},state.fire_texture_layer,{},
            {.501953125F,.001953125F,.49609375F,.49609375F}};
        vkCmdPushConstants(command_buffer,state.particle_pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
        vkCmdBindVertexBuffers(command_buffer,0,1,&state.spell_particle_buffer,&offset);
        vkCmdDraw(command_buffer,count,1,0,0);
        vkCmdBindVertexBuffers(command_buffer,0,1,&state.particle_vertex_buffer,&offset);
    }
    if(state.basic_cast.flying){
        const auto& cast=state.basic_cast;
        const float phase=std::clamp(cast.age/cast.duration,0.0F,1.0F);
        for(unsigned i=0;i<12;++i){
            const float trail=std::max(0.0F,phase-float(i)*0.035F);
            const auto center=AddVector(cast.origin,ScaleVector(
                SubtractVector(cast.destination,cast.origin),trail));
            const float size=0.10F+trail*0.22F+float(i)*0.006F;
            Matrix4 model{};
            const auto normal=SubtractVector(state.last_player,center);
            if(!BuildRibbonModel(AddVector(center,{0,-size/2,0}),AddVector(center,{0,size/2,0}),
                                 normal,size,0,&model))continue;
            const ParticlePushConstants push{MultiplyMatrices(view_projection,model),
                {0.7F,0.83F,1.0F,(1.0F-phase)*0.26F},state.smoke_texture_layer};
            vkCmdPushConstants(command_buffer,state.particle_pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,
                               0,sizeof(push),&push);
            vkCmdDraw(command_buffer,static_cast<std::uint32_t>(kParticleQuad.size()),1,0,0);
        }
    }
    vkCmdBindPipeline(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                      state.effect_pipeline);

    vkCmdBindVertexBuffers(command_buffer, 0, 1,
                           &state.glow_vertex_buffer, &offset);
    const auto draw_radial_glow = [&](const GlowEmitter& glow,
                                      const float pulse,
                                      const std::array<float, 3>& normal) {
        const float radius = glow.radius * pulse;
        const std::array<float, 3> start{
            glow.position[0], glow.position[1] - radius, glow.position[2]};
        const std::array<float, 3> end{
            glow.position[0], glow.position[1] + radius, glow.position[2]};
        Matrix4 model{};
        if (!BuildRibbonModel(start, end, normal, radius * 2.0F, 0.0F,
                              &model)) return;
        const WandPushConstants push{
            MultiplyMatrices(view_projection, model),
            {2.45F, 1.28F, 0.32F, 0.13F * glow.intensity}};
        vkCmdPushConstants(command_buffer, state.wand_pipeline_layout,
                           VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push), &push);
        vkCmdDraw(command_buffer,
                  static_cast<std::uint32_t>(state.glow_vertices.size()),
                  1, 0, 0);
    };
    if(state.basic_cast.charging){
        const auto& aim=state.basic_cast.aim;
        std::array<float,3> normal{},side{};
        if(NormalizeVector(SubtractVector(state.last_player,aim),&normal) &&
           NormalizeVector(CrossVector({0,1,0},normal),&side)){
            for(unsigned i=0;i<2;++i){
                const float angle=effect_seconds*5.0F+float(i)*kTau*0.5F;
                auto center=AddVector(aim,ScaleVector(side,std::cos(angle)*0.09F));
                center[1]+=std::sin(angle)*0.09F;
                Matrix4 model{};
                if(!BuildRibbonModel(AddVector(center,{0,-0.055F,0}),AddVector(center,{0,0.055F,0}),
                                     normal,0.11F,0,&model))continue;
                const WandPushConstants push{MultiplyMatrices(view_projection,model),
                    i==0?std::array<float,4>{2,0.03F,0.03F,0.9F}:std::array<float,4>{0.03F,2,2,0.9F}};
                vkCmdPushConstants(command_buffer,state.wand_pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,
                                   0,sizeof(push),&push);
                vkCmdDraw(command_buffer,static_cast<std::uint32_t>(state.glow_vertices.size()),1,0,0);
            }
        }
    }
    for (const auto& glow : state.glows) {
        const float pulse = 0.94F + 0.06F * std::sin(
            effect_seconds * 7.0F + glow.phase);
        draw_radial_glow(glow, pulse, {1.0F, 0.0F, 0.0F});
        draw_radial_glow(glow, pulse, {0.0F, 0.0F, 1.0F});
        draw_radial_glow(glow, pulse,
                         {0.70710678F, 0.0F, 0.70710678F});
    }
    // TriggerLight glows on Lumos maps come from world_fx, not AppendLumosGlows.

}

bool QuestScene::IsFrontEndVisible() const {return state_->frontend.Visible();}
bool QuestScene::IsWorldPaused() const {return state_->frontend.PausesWorld();}
unsigned QuestScene::LessonRound() const {
    if(HasWalkingSpellLesson(state_->map_id)&&state_->charms.active_lesson>=0)return state_->charms.lesson.round;
    return state_->map_id==0&&state_->frontend.progress.quest_stage==20?state_->frontend.progress.lesson_passes:0;
}
void QuestScene::UpdateExitTracking(const ViewPose& local_head,const ViewPose& reference,bool valid){
    ViewPose camera;bool first_person=false;
    state_->exit_return.valid=false;
    if(valid&&state_->tracking_active&&GetCinematicCameraPose(&camera,&first_person)&&first_person)
        (void)state_->exit_return.Capture(camera,local_head,reference);
}
bool QuestScene::ConsumePlayerPlacement(std::array<float,3>* position,float* yaw) {
    if(!position||!yaw||!state_->restore_pending)return false;
    *position=state_->placement.player;*yaw=state_->placement.yaw;
    if(state_->map_id==2){state_->broom.session.previous_valid=false;broom::ResetFlight(state_->broom.motion);}
    state_->restore_pending=false;state_->platform_transport={};state_->first_step.Reset();return true;
}
bool QuestScene::ConsumePlayerTransport(std::array<float,3>* displacement) {
    if(!displacement)return false;
    *displacement=state_->platform_transport;state_->platform_transport={};
    return DotVector(*displacement,*displacement)>0;
}
void QuestScene::StartRonEncounter(){
    auto& state=*state_;
    if(state.jump.active||state.climb.active)return;
    state.intro_cutscene=state.ron_intro;
    state.intro_cutscene.playing=true;
    state.frontend.progress.quest_stage=2;
    for(auto& track:state.intro_cutscene.tracks){
        if(track.actor_reference==kHarryActorReference){
            track.position=state.last_player;
            track.position[1]-=kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters;
        }
        for(auto& actor:state.character_draws)if(actor.actor_reference==track.actor_reference){
            actor.enabled=actor.actor_reference!=1390; // This authored track contains only disabled moves.
            actor.active_clip="breathe";actor.animation_time=0;
            actor.cutscene_offset=SubtractVector(track.position,actor.base_origin);
        }
    }
    state.audio.StopDialogue();
    GroundCutsceneCast(state.intro_cutscene,state.character_draws,state.collision_triangles);
    SaveCheckpoint();
    HPVR_LOGI("[hpvr.quest.first] status=RON_ENCOUNTER object=CutScene51 source=OWNED_SCRIPT");
}
void QuestScene::StartTwinsEncounter(){
    auto& state=*state_;if(state.jump.active||state.climb.active)return;
    state.intro_cutscene=state.twins_intro;state.intro_cutscene.playing=true;
    state.frontend.progress.quest_stage=5;
    for(auto& track:state.intro_cutscene.tracks)for(auto& actor:state.character_draws)
        if(actor.actor_reference==track.actor_reference){
            if(actor.actor_reference==kHarryActorReference||actor.actor_reference==1348)
                track.position=AddVector(actor.base_origin,actor.cutscene_offset);
            if(actor.actor_reference==kHarryActorReference){
                track.position=state.last_player;track.position[1]-=kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters;
            }
            actor.enabled=true;actor.active_clip="breathe";actor.animation_time=0;
            actor.cutscene_offset=SubtractVector(track.position,actor.base_origin);
        }
    GroundCutsceneCast(state.intro_cutscene,state.character_draws,state.collision_triangles);
    state.audio.StopDialogue();SaveCheckpoint();
    HPVR_LOGI("[hpvr.quest.twins] status=STARTED scene=CutScene52 lesson=CLIMB");
}
bool QuestScene::CanCast() const{
    const auto& s=*state_;
    if(!MapAllowsSpellInput(s.map_id,SpellInputPath::Gesture))return false;
    if(s.death_time>=0)return false;
    if(s.sneak_frozen)return false;
    if(s.map_id==kHogwartsReturnMapId&&ReturnCarrying(s.return_duel))return false;
    if(HasFluffyBoss(s.map_id)&&s.fluffy.level.flute.equipped)return false; // the flute replaces the wand
    if(ChessLocksPlayer())return false;  // no spells on the board
    if(HasEndingScene(s.map_id))return false;  // Snapes_Office: spectator
    if(IsWalkingSpellMap(s.map_id))return s.tracking_active&&!s.challenge.complete&&!IsCutscenePlaying()&&!IsFrontEndVisible()&&
        (!HasWalkingSpellLesson(s.map_id)||s.charms.active_lesson<0||(s.charms.lesson_wait==0&&!s.charms.finish_pending&&!s.audio.DialogueBusy()));
    const bool lesson=s.frontend.progress.quest_stage==20&&s.lesson_intro_started&&
        s.lesson_wait==0&&!s.audio.DialogueBusy()&&!s.lesson_finish_pending&&s.frontend.progress.lesson_passes<4;
    return s.tracking_active&&(lesson||s.frontend.progress.quest_stage==23)&&!IsCutscenePlaying()&&!IsFrontEndVisible();
}
bool QuestScene::IsGestureLesson() const{return (state_->map_id==0&&state_->frontend.progress.quest_stage==20)||
    (HasWalkingSpellLesson(state_->map_id)&&state_->charms.active_lesson>=0);}
bool QuestScene::WantsGesture() const{return CanCast()&&(IsGestureLesson()||UsesGestureCasting(state_->frontend.vr.casting_mode));}
bool QuestScene::GestureTargetLocked() const{return CanCast()&&(IsGestureLesson()||(state_->wand_lock_valid&&!state_->wand_cast_consumed));}
void QuestScene::SetVoiceStatus(unsigned status){
    status=std::min(status,7U);
    if(state_->voice_status!=status){
        state_->voice_status=state_->frontend.voice_status=status;
        HPVR_LOGI("[hpvr.quest.voice] status=STATE_CHANGE state=%u waveform_log=NONE",status);
    }
}
bool QuestScene::VoiceCaptureAllowed() const{
    // Only the supported voice-casting map may keep input ready. CanCast
    // excludes death, completion, menus, cutscenes and inactive tracking.
    return MapAllowsSpellInput(state_->map_id,SpellInputPath::Voice)&&CanCast()&&!IsGestureLesson()&&
        GestureSpellHasVoice(ActiveGestureSpell());  // every voiced spell
}
std::int32_t QuestScene::VoiceTarget(std::array<float,3>* point) const{
    const auto& s=*state_;
    if(!VoiceCaptureAllowed()||!s.tracking_active||s.frontend.Visible()||IsCutscenePlaying()||
       !s.basic_cast.charging||s.wand_cast_consumed||s.audio.SpeechBusy())return 0;
    if(point)*point=s.wand_lock_valid?s.wand_lock_point:s.basic_cast.aim;
    return s.wand_lock_valid?s.wand_lock_actor:s.aim_actor;
}
bool QuestScene::DispatchVoiceCast(std::int32_t target,const std::array<float,3>&,const ViewPose& wand){
    auto& s=*state_;Matrix4 model{};
    std::array<float,3> point{};
    if(!s.frontend.vr.voice_cast||target<=0||VoiceTarget(&point)!=target||!BuildRigidTransform(wand,&model))return false;
    const std::array<float,3> forward{-model[8],-model[9],-model[10]};
    const auto tip=AddVector({model[12],model[13],model[14]},ScaleVector(forward,.34F));
    std::array<float,3> direction{};if(!NormalizeVector(SubtractVector(point,tip),&direction))return false;
    s.wand_lock_valid=true;s.wand_lock_actor=target;s.wand_lock_point=point;
    LaunchChallengeSpell(tip,direction,tip,++s.automatic_cast_serial);
    // Keep the target and trigger hold, but require a NEW utterance after the
    // game's incantation and its speaker tail have finished.
    s.wand_lock_valid=true;s.wand_lock_actor=target;s.wand_lock_point=point;
    s.basic_cast.charging=true;s.basic_cast.require_release=false;s.wand_cast_consumed=true;
    s.voice_repeat.Begin();s.voice_cast_this_hold=true;
    HPVR_LOGI("[hpvr.quest.voice] status=CAST keyword=%s target=%d",
        VoiceKeywordLabel(VoiceSpellForGesture(ActiveGestureSpell()).value_or(VoiceSpell::Flipendo)).data(),target);
    return true;
}
void QuestScene::SetSupportedRefreshRates(const std::vector<int>& rates){
    if(state_->frontend.refresh_rates!=rates)state_->frontend.refresh_rates=rates;
}
void QuestScene::SetTrackingActive(bool active){
    auto& s=*state_;
    if(s.map_id==2&&s.tracking_active!=active){s.broom.session.previous_valid=false;broom::ResetFlight(s.broom.motion);}
    s.tracking_active=active;
    if(!active)s.exit_return.valid=false;
    s.audio.SetPresentationAudio(active&&s.frontend.WorldVisible(),!active||s.frontend.PausesAudio());
}
void QuestScene::StartTutorialScene(bool reward){
    auto& s=*state_;s.intro_cutscene=reward?s.card_scene:s.lesson_exit;
    s.exit_return={};
    s.intro_cutscene.playing=true;s.frontend.progress.quest_stage=reward?21U:22U;
    for(auto& t:s.intro_cutscene.tracks){
        if(t.actor_reference==1477)t.actor_reference=1329;
        if(t.actor_reference==1506)t.actor_reference=1326;
        for(auto& a:s.character_draws)if(t.actor_reference==a.actor_reference){
            t.position=AddVector(a.base_origin,a.cutscene_offset);
            if(t.actor_reference==kHarryActorReference){t.position=s.last_player;t.position[1]-=kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters;}
            a.enabled=true;a.active_clip="breathe";a.animation_time=0;
        }
    }
    GroundCutsceneCast(s.intro_cutscene,s.character_draws,s.collision_triangles);
    s.audio.StopDialogue();SaveCheckpoint();
}
void QuestScene::RejectLessonGesture(){
    if(HasWalkingSpellLesson(state_->map_id)){SubmitCharmsLesson(0);return;}
    auto& s=*state_;if(s.map_id!=0||s.frontend.progress.quest_stage!=20||s.lesson_wait>0)return;
    // The original lesson repeats tier one; later failures finish with the
    // tiers already earned. Relaxed practice may retry every tier instead.
    s.lesson_finish_pending=!s.frontend.vr.relaxed_lesson&&s.frontend.progress.lesson_passes>0;
    if(auto i=GameplayDialogueIndex(s.frontend.assets,"quirrell_lesson_43")){
        (void)s.audio.PlayDialogue(*i);s.lesson_wait=s.audio.DialogueDurationSeconds(*i);
    }
}
void QuestScene::StartStoryEncounter(unsigned index){
    auto& state=*state_;if(index>=state.story_encounters.size()||state.jump.active||state.climb.active)return;
    state.intro_cutscene=state.story_encounters[index];state.intro_cutscene.playing=true;
    // A replaced scene must not leave an orphaned locomotion animation.
    for(auto& a:state.character_draws)if(a.active_clip=="run"||a.active_clip=="walk")a.active_clip="breathe";
    if(index==0&&state.frontend.progress.quest_stage>=16)
        state.frontend.progress.filch_resume_stage=state.frontend.progress.quest_stage;
    state.frontend.progress.quest_stage=13+index*2;
    for(auto& track:state.intro_cutscene.tracks)for(auto& actor:state.character_draws)
        if(actor.actor_reference==track.actor_reference){
            if(actor.actor_reference==kHarryActorReference){track.position=state.last_player;
                track.position[1]-=kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters;}
            actor.cutscene_offset=SubtractVector(track.position,actor.base_origin);
            actor.enabled=true;actor.active_clip="breathe";actor.animation_time=0;
        }
    GroundCutsceneCast(state.intro_cutscene,state.character_draws,state.collision_triangles);
    state.audio.StopDialogue();SaveCheckpoint();
    HPVR_LOGI("[hpvr.quest.story] status=STARTED scene=%s",state.intro_cutscene.object_name.c_str());
}
void QuestScene::StartJumpLesson(bool finish){
    auto& state=*state_;if(state.jump.active||state.climb.active)return;
    if(!finish)state.bean_twins_staged=false;
    MoveTwinsToNextRoom(finish); // Repair saved C30 actors stuck in walls too.
    state.intro_cutscene=finish?state.jump_finish:state.next_room;
    state.intro_cutscene.playing=true;state.frontend.progress.quest_stage=finish?11U:9U;
    for(auto& track:state.intro_cutscene.tracks){
        if(track.actor_reference==1346||track.actor_reference==1477)track.actor_reference=1329;
        if(track.actor_reference==1233||track.actor_reference==1506)track.actor_reference=1326;
        if(track.actor_reference==kHarryActorReference){
            track.position=state.last_player;track.position[1]-=kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters;
        }
        for(auto& actor:state.character_draws)if(actor.actor_reference==track.actor_reference){
            if(track.actor_reference==1329||track.actor_reference==1326)
                track.position=AddVector(actor.base_origin,actor.cutscene_offset);
            actor.enabled=true;actor.active_clip="breathe";actor.animation_time=0;
            actor.yaw=actor.desired_yaw;
        }
    }
    GroundCutsceneCast(state.intro_cutscene,state.character_draws,state.collision_triangles);
    state.audio.StopDialogue();SaveCheckpoint();
    HPVR_LOGI("[hpvr.quest.jump_lesson] status=STARTED scene=%s",state.intro_cutscene.object_name.c_str());
}
void QuestScene::StartTwinsTransition(bool after_peeves){
    auto& state=*state_;if(state.jump.active||state.climb.active)return;
    if(!after_peeves){
        MoveTwinsToNextRoom(false);state.frontend.progress.twins_departed=true;
        SaveCheckpoint();return;
    }
    if(ApplyFirstPeevesContact(state.frontend.progress))state.health_flash_time=2;
    state.intro_cutscene=after_peeves?state.peeves_departure:state.twins_transfer;
    state.intro_cutscene.playing=true;
    if(after_peeves){state.frontend.progress.peeves_phase=2;state.peeves_time=0;}
    else state.frontend.progress.twins_departed=true;
    for(auto& track:state.intro_cutscene.tracks){
        if(track.actor_reference==1346)track.actor_reference=1329;
        if(track.actor_reference==1233)track.actor_reference=1326;
        for(auto& actor:state.character_draws)if(actor.actor_reference==track.actor_reference){
            if(track.actor_reference!=1329&&track.actor_reference!=1326)
                track.position=AddVector(actor.base_origin,actor.cutscene_offset);
            if(track.actor_reference==kHarryActorReference){track.position=state.last_player;
                track.position[1]-=kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters;}
            actor.enabled=true;actor.active_clip="breathe";actor.animation_time=0;
        }
    }
    GroundCutsceneCast(state.intro_cutscene,state.character_draws,state.collision_triangles);
    state.audio.StopDialogue();SaveCheckpoint();
    HPVR_LOGI("[hpvr.quest.twins] status=AUTHORED_TRANSITION scene=%s camera=%s",state.intro_cutscene.object_name.c_str(),after_peeves?"THEATRICAL":"UNCHANGED");
}
void QuestScene::MoveTwinsToNextRoom(bool finish){
    auto& state=*state_;
    if(finish)state.bean_twins_staged=true;
    const auto& destination=finish?state.jump_finish:state.next_room;
    for(const auto& track:destination.tracks)for(auto& actor:state.character_draws){
        if(((track.actor_reference==1346||track.actor_reference==1477) && actor.actor_reference==1329) ||
           ((track.actor_reference==1233||track.actor_reference==1506) && actor.actor_reference==1326)){
            auto position=track.position;float floor=position[1];
            if(!finish)for(const auto& loc:state.twins_transfer.locations)
                if(AsciiFold(loc.alias)==(actor.actor_reference==1329?"fredloc":"georgeloc"))position=loc.position;
            if(FindPropGroundBelow(state.collision_triangles,position,&floor))position[1]=floor;
            actor.cutscene_offset=SubtractVector(position,actor.base_origin);
            actor.active_clip="breathe";actor.enabled=true;
            // Stage facing the player approach, not the discarded retail clone yaw.
            const auto facing=SubtractVector(destination.trigger_position,position);
            actor.yaw=actor.desired_yaw=std::atan2(facing[0],facing[2]);
            const auto i=static_cast<std::size_t>(&actor-state.character_draws.data());
            (void)state.spell_targets.SetSceneOffset(i,actor.cutscene_offset);
        }
    }
}
void QuestScene::StartOpening(){
    State& state=*state_;
    state.reward_approach={};state.health_flash_time=0;state.lesson_ghost_time=0;state.ambient_ghost={};state.card_pickup={};state.pickup_flights.clear();
    state.jump={};state.jump_pending=false;state.climb={};
    state.bean_twins_staged=false;
    state.tut1_peeves={};state.peeves_time=0;state.lesson_intro_started=false;state.lesson_wait=0;state.peeves_hit=false;state.damage_cooldown=0;
    state.intro_cutscene=state.initial_intro;
    state.intro_cutscene.playing=true;
    state.cutscene_view={};state.scene_tail={};state.cutscene_fade.OpenLevel();state.cutscene_fade.SceneStarted(CutsceneHasFadeIn(state.intro_cutscene));
    state.frontend.progress.quest_stage=0;
    state.children.pending.clear();state.children.actors.clear();state.children.time=0;
    state.bump_states.clear();state.bump_actor=0;state.bump_cooldown=2;
    state.children.spawned=state.children.destroyed=state.children.ground_misses=0;
    for(auto& spawner:state.children.spawners)spawner.next_choice=0;
    for(auto& door:state.doors){door.phase=0;door.opening=false;}
    for(std::size_t i=0;i<state.character_draws.size();++i){
        auto& actor=state.character_draws[i];actor.cutscene_offset={};
        actor.enabled=actor.actor_reference==1672 || actor.actor_reference==kHarryActorReference||IsClassroomActor(actor.actor_reference);
        actor.yaw=actor.desired_yaw=actor.base_yaw;actor.animation_time=0;actor.active_clip="breathe";
        (void)state.spell_targets.SetSceneOffset(i,{});
    }
    GroundCutsceneCast(state.intro_cutscene,state.character_draws,state.collision_triangles);
    state.frontend.BeginGame();state.frontend.progress.phase=1;state.frontend.progress.page=14;
    state.frontend.screen=FrontScreen::Objective;state.frontend.selection=0;
    state.frontend.paused=FrontScreen::Game;
    if(!state.frontend.Save())return;
    state.audio.StopDialogue();
    // Lev_Tut1 opens silent; CutScene4 sends FlybyMusic itself.
    state.frontend.progress.activated_events.clear();ResetMapZeroAudio();ResumeLevelMusic();
    HPVR_LOGI("[hpvr.quest.cutscene] status=STARTED object=CutScene4 trigger=NEW_GAME vr_camera=AUTHORED_TARGET_HEAD_RELATIVE");
}
void QuestScene::RestoreCurrentProgress(){
    auto& state=*state_;auto& front=state.frontend;
    const auto near_level=UseCollisionGrid(state);
    if(state.map_id!=0){RestoreTransferredProgress(front.progress,front.slot);return;}
    state.audio.ClearEffects();  // map 0 restore: same pool clear as RestoreTransferredProgress
        state.lesson_finish_pending=false;state.first_step.Reset();state.exit_return={};
        state.reward_approach={};
        state.lesson_ghost_time=0;
        state.jump={};state.jump_pending=false;
        state.climb={};
        state.audio.StopDialogue();
        if(front.progress.phase==0){front.BeginStory(front.progress.page);state.audio.SelectMusic(1);
            state.intro_cutscene.playing=false;}
        else if(front.progress.phase==1)StartOpening();
        else{
            state.cutscene_view={};state.scene_tail={};state.cutscene_fade.OpenLevel();
            state.intro_cutscene.playing=false;state.intro_cutscene.camera_active=false;
            state.children.pending.clear();state.children.actors.clear();
            for(auto& actor:state.character_draws){
                if(IsClassroomActor(actor.actor_reference))actor.enabled=true;
                if(actor.actor_reference==1348)actor.enabled=front.progress.quest_stage>=2;
                if(actor.actor_reference==1396||actor.actor_reference==1390)actor.enabled=false;
                if(actor.actor_reference==1329||actor.actor_reference==1326)actor.enabled=front.progress.quest_stage>=1;
            }
            const std::array<std::int32_t,11> ids{1672,kHarryActorReference,1348,1329,1326,1510,1627,1538,1618,1296,777};
            for(std::size_t j=0;j<ids.size();++j)for(std::size_t i=0;i<state.character_draws.size();++i){
                auto& actor=state.character_draws[i];if(actor.actor_reference!=ids[j])continue;
                if(j>=5)actor.enabled=true;
                const auto& pose=front.progress.cast[j];
                actor.cutscene_offset={pose[0],pose[1],pose[2]};
                auto feet=AddVector(actor.base_origin,actor.cutscene_offset);
                if(GroundScriptActor(state.collision_triangles,feet,feet,false,&feet))
                    actor.cutscene_offset=SubtractVector(feet,actor.base_origin);
                RestoreSavedYaw(actor,pose[3],state.player_start_yaw);
                actor.active_clip="breathe";actor.animation_time=0;
                (void)state.spell_targets.SetSceneOffset(i,actor.cutscene_offset);
            }
            for(std::size_t j=0;j<2;++j){state.doors[j].phase=front.progress.doors[j];
                state.doors[j].opening=front.progress.doors[j]>0.5F;}
            for(auto& door:state.doors)if(door.tag=="fgsec1"){
                door.opening=front.progress.quest_stage>=6;door.phase=door.opening?1.0F:0.0F;
            }
            for(auto& door:state.doors)if(door.tag=="fgsec2"){
                door.opening=front.progress.card_awarded;door.phase=door.opening?1.0F:0.0F;
            }
            RestoreTutorialDoors(state.tutorial_doors,state.doors,state.beans,front.progress);
            state.bump_states.clear();state.bump_actor=0;state.bump_cooldown=2;
            state.placement=front.progress;
            float floor;
            if(FindPropGroundBelow(state.collision_triangles,state.placement.player,&floor))
                state.placement.player[1]=floor+kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters;
            state.restore_pending=true;
            front.BeginGame();ResetMapZeroAudio();ResumeLevelMusic();
            if(front.progress.quest_stage==6){
                // C30 may have saved the first pair halfway into a wall.
                auto waiting=state.twins_intro;
                std::erase_if(waiting.tracks,[](const auto& t){return t.actor_reference!=1329&&t.actor_reference!=1326;});
                for(auto& t:waiting.tracks)for(const auto& loc:waiting.locations)
                    if(AsciiFold(loc.alias)==(t.actor_reference==1329?"fredloc":"georgeloc"))t.position=loc.position;
                PlaceWaitingTwins(waiting,state.character_draws,state.collision_triangles);
                front.progress.twins_departed=false;
            }
            if((front.progress.quest_stage==7||front.progress.quest_stage==8)&&front.progress.twins_departed)MoveTwinsToNextRoom();
            state.bean_twins_staged=false;
            state.tut1_peeves={};state.peeves_time=0;state.lesson_intro_started=false;state.lesson_wait=0;state.peeves_hit=false;state.damage_cooldown=0;
            for(auto& actor:state.character_draws)if(actor.actor_reference==2968)actor.enabled=false;
            if(front.progress.quest_stage==10&&front.progress.peeves_phase==1)front.progress.peeves_phase=0;
            if(front.progress.quest_stage==10&&front.progress.peeves_phase==2){
                state.last_player=state.placement.player;StartTwinsTransition(true);
            }
            if(front.progress.quest_stage==10&&front.progress.peeves_phase==3)MoveTwinsToNextRoom(true);
            if(front.progress.quest_stage>=1&&front.progress.quest_stage<=4){
                PlaceWaitingTwins(state.twins_intro,state.character_draws,state.collision_triangles);
            }
            if(front.progress.quest_stage==2){
                state.last_player=state.placement.player;StartRonEncounter();
            }
            if(front.progress.quest_stage==5){
                state.last_player=state.placement.player;
                if(RonAtTwins(state.ron_lead,state.character_draws))StartTwinsEncounter();
                else front.progress.quest_stage=4; // Recover older saves with Ron downstairs.
            }
            if(front.progress.quest_stage==9||front.progress.quest_stage==11){
                state.last_player=state.placement.player;StartJumpLesson(front.progress.quest_stage==11);
            }
            if(front.progress.quest_stage>=13&&front.progress.quest_stage<20&&(front.progress.quest_stage%2)==1){
                state.last_player=state.placement.player;StartStoryEncounter((front.progress.quest_stage-13)/2);
            }
            if(front.progress.quest_stage==21||front.progress.quest_stage==22){
                state.last_player=state.placement.player;StartTutorialScene(front.progress.quest_stage==21);
            }
            HPVR_LOGI("[hpvr.quest.save] status=RESTORED slot=%u story=SKIPPED cutscene=SKIPPED",front.slot+1);
            if(front.progress.quest_stage==23)RequestLevelTravel({});
        }
}
void QuestScene::SaveCheckpoint(bool authored){
    State& state=*state_;auto& saved=state.frontend.progress;
    // Snapes_Office: only the arrival autosave is kept (retail EndGame turns saves
    // off), so Continue replays the ending; the end game adds completed_maps bit 29 itself.
    if(HasEndingScene(state.map_id)){(void)authored;return;}
    if(state.map_id==2){SaveBroomProgress();return;}
    if(IsRemChaseMap(state.map_id)){SaveRemChaseProgress();return;}  // map-start snapshot only
    if(IsFlyKeysMap(state.map_id)){SaveFlyKeysProgress();return;}  // map-start snapshot only
    if(state.death_time>=0)return;
    // A Quidditch save resumes at the match start (the
    // retail match has no checkpoints; GameLost reloads the level). Inventory,
    // health and carried stars stay; the event graph and world bank do not.
    if(HasQuidditchMatch(state.map_id)){
        saved.map_id=state.map_id;saved.phase=2;saved.page=14;saved.graph_state.clear();saved.world_state.clear();
        saved.player={0,kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters,0};saved.yaw=0;
        const bool committed=state.frontend.Save();
        HPVR_LOGI("[hpvr.quest.quidditch.save] status=%s slot=%u resume=MATCH_START",committed?"COMMITTED":"FAILED",state.frontend.slot+1);
        return;
    }
    if(IsWalkingSpellMap(state.map_id)){
        if(!state.challenge.graph.healthy())return;
        // A menu save persists the last book/level-start snapshot, never a
        // transient position on a moving platform or in front of a fall.
        if(!authored){
            if(state.challenge_start_checkpoint_valid){
                auto checkpoint=state.challenge_start_checkpoint;
                checkpoint.generation=std::max(checkpoint.generation,saved.generation);
                if(WriteProgress(state.frontend.saves,state.frontend.slot,&checkpoint)){
                    state.challenge_start_checkpoint=checkpoint;saved.generation=checkpoint.generation;
                }
            }
            return;
        }
        saved.map_id=state.map_id;saved.phase=2;saved.page=14;saved.health=campaign_flow::SavedHealth(saved.health);
        if(HasCharmsScene(state.map_id))saved.charms_state=SaveCharmsState(state.charms);
        saved.player=SafeCheckpointHead(state.last_player,state.climb,state.jump);saved.yaw=state.last_yaw;
        saved.graph_state=state.challenge.graph.Serialize();saved.challenge_stars=state.challenge.graph.star_count();
        std::ostringstream physical;physical<<"CHALLENGE_WORLD "<<ChallengeWorldVersion(state.map_id)<<' '<<std::setprecision(9)<<state.doors.size()<<' ';
        for(const auto& d:state.doors){physical<<d.actor_reference<<' '<<d.phase<<' '<<d.opening<<' '<<d.completion_sent<<' '<<SavedMoverHold(d)<<' '<<d.loop_started<<' ';
            for(float v:d.grid_offset)physical<<v<<' ';for(float v:d.grid_target)physical<<v<<' ';
            physical<<std::quoted(movers::SaveMotion(d.motion))<<' ';}
        physical<<state.character_draws.size()<<' ';
        for(const auto& a:state.character_draws){physical<<a.actor_reference<<' '<<a.enabled<<' '<<SavedYaw(a,state.challenge.source_yaw)<<' ';
            for(float v:mover_riders::SavedSceneOffset(state.intro_cutscene,a,state.collision_triangles))physical<<v<<' ';}
        physical<<state.challenge.barrel_stage<<' '<<state.challenge.barrel_time<<' '<<state.challenge.gnome_hits.size()<<' ';
        for(const auto& [ref,hits]:state.challenge.gnome_hits)physical<<ref<<' '<<hits<<' ';
        // A save during a scene restarts that scene with its authored initial commands.
        physical<<state.challenge.active_scene<<' '<<state.challenge.complete<<' '<<state.challenge.pending_scenes.size();
        for(auto ref:state.challenge.pending_scenes)physical<<' '<<ref;
        physical<<' '<<state.challenge.gnome_active.size();for(auto ref:state.challenge.gnome_active)physical<<' '<<ref;
        if(HasReturnBattle(state.map_id))physical<<' '<<std::quoted(SaveReturnBattle(state.hogwarts_return));
        if(HasReturnBattle(state.map_id))physical<<' '<<std::quoted(SaveReturnDuel(state.return_duel));
        if(HasGroundsRuntime(state.map_id))physical<<' '<<std::quoted(SaveGrounds(state.grounds));
        if(state.fire2.loaded)physical<<' '<<std::quoted(SaveGrounds(state.grounds))<<' '<<std::quoted(SaveFire2(state.fire2));
        if(HasFire1Runtime(state.map_id))physical<<' '<<std::quoted(state.fire1.level.Save());
        if(IsPreDungeonQuestMap(state.map_id))physical<<' '<<std::quoted(SavePreDungeon(state.predungeon));
        if(HasDungeonRuntime(state.map_id))physical<<' '<<std::quoted(state.dungeon.runtime.Serialize());
        if(state.dungeonb.loaded())physical<<' '<<std::quoted(state.dungeonb.Serialize());
        if(IsSneakQuestMap(state.map_id))physical<<' '<<std::quoted(SaveSneakRuntime(state.sneak));
        if(HasFluffyBoss(state.map_id))physical<<' '<<std::quoted(fluffy_level::Serialize(state.fluffy.level)); // must match InitialChallengeWorldSnapshot
        if(HasSnareRoom(state.map_id))physical<<' '<<std::quoted(state.snare.room.Serialize());
        if(state.lumos_peeves_loaded)physical<<' '<<std::quoted(SaveReturnBattle(state.lumos_peeves));  // optional on restore (row 15; the row-12 GROUNDS field stays last)
        if(state.lumos_patrol.loaded)physical<<' '<<std::quoted(SavePreDungeon(state.lumos_patrol));  // optional on restore
        if(HasTrollChase(state.map_id))physical<<' '<<std::quoted(SaveTrollCheckpoint(state.troll));  // must match InitialChallengeWorldSnapshot
        if(HasGroundsSnails(state.map_id))physical<<' '<<std::quoted(SaveGrounds(state.grounds)); // last field, optional on restore
        physical<<LooseObjectsField(state.loose_beans,state.passing_zones,state.children);  // optional, after every other field
        physical<<resting_rewards::RestingField(state.beans,saved,physical.str().size());  // optional, the last field
        saved.world_state=physical.str();
        state.challenge_start_checkpoint=saved;state.challenge_start_checkpoint_valid=true;
        const bool committed=state.frontend.Save();
        if(committed)state.challenge_start_checkpoint=saved;
        HPVR_LOGI("[hpvr.quest.challenge.checkpoint] status=%s source=AUTHORED slot=%u",committed?"COMMITTED":"MEMORY_ONLY",state.frontend.slot+1);
        return;
    }
    // Keep inventory durable in mid-air, but resume from supported takeoff.
    if(state.frontend.screen==FrontScreen::Story || state.frontend.paused==FrontScreen::Story){
        if(state.frontend.screen!=FrontScreen::Game){saved.phase=0;saved.page=state.frontend.page;}
    } else if(IsCutscenePlaying() && state.intro_cutscene.object_name=="cutscene4"){saved.phase=1;saved.page=14;}
    else{
        saved.phase=2;saved.page=14;saved.player=SafeCheckpointHead(state.last_player,state.climb,state.jump);saved.yaw=state.last_yaw;
        const std::array<std::int32_t,11> ids{1672,kHarryActorReference,1348,1329,1326,1510,1627,1538,1618,1296,777};
        for(std::size_t j=0;j<ids.size();++j)for(const auto& actor:state.character_draws)
            if(actor.actor_reference==ids[j])saved.cast[j]={actor.cutscene_offset[0],
                actor.cutscene_offset[1],actor.cutscene_offset[2],SavedYaw(actor,state.player_start_yaw)};
        for(std::size_t j=0;j<std::min<std::size_t>(2,state.doors.size());++j)saved.doors[j]=state.doors[j].phase;
    }
    const bool ok=state.frontend.Save();
    HPVR_LOGI("[hpvr.quest.save] status=%s slot=%u phase=%u page=%u generation=%llu",
        ok?"COMMITTED":"FAILED",state.frontend.slot+1,saved.phase,saved.page,
        static_cast<unsigned long long>(saved.generation));
}
#include "quest_snare_runtime.inl"
#include "quest_incendio_runtime.inl"
#include "quest_creature_runtime.inl"
#include "quest_fire1_runtime.inl"
#include "quest_lev3_intro_runtime.inl"
#include "quest_dungeon_runtime.inl"
#include "quest_dungeonb_runtime.inl"
#include "quest_troll_runtime.inl"
#include "quest_sneak_scene.inl"
#include "quest_fluffy_runtime.inl"
#include "quest_chess_runtime.inl"
#include "quest_flow_runtime.inl" // story-book interludes
#include "quest_finale_runtime.inl"
#include "quest_ending_runtime.inl"
#include "quest_mesh_variants_runtime.inl"
#include "quest_cutscene_presentation.inl"
#include "quest_challenge_runtime.inl"
#include "quest_broom_runtime.inl"
#include "quest_remchase_runtime.inl"
#include "quest_quidditch_runtime.inl" // Quidditch (guarded inside)
#include "quest_flykeys_runtime.inl"
#include "quest_audiohud_runtime.inl"
#include "quest_charms_runtime.inl"
#include "quest_quidditch_brake.inl"  // Quidditch brake vs pause
#ifdef HPVR_DEVELOPER_MAPS
#include "quest_bench_runtime.inl"
#include "quest_flow_bench.inl"
#if defined(HPVR_PCVR)
#include "quest_bench_probes.inl"  // pickup life-cycle log, dump
#include "quest_progress_bench.inl"  // floors probe
#include "quest_health_frog_bench.inl"  // `health`, `frogroll`
#include "quest_vendor_bench.inl"  // beans
#include "quest_chase_bench.inl"  // `play chase`
#include "quest_guard_wait_bench.inl"  // `waitguard`, `guardlog`
#include "quest_guard_log_bench.inl"  // guards, guardlog, waitguard
#endif
#endif

bool QuestScene::LevelSelectProgress(unsigned map_id,ProgressSave* progress){
    const auto prior=levels::LevelSelectStart(map_id); // + Lumos seed.
    if(!prior||!progress)return false;
    ProgressSave p{};
    p.map_id=map_id;
    p.phase=map_id!=0?2:1;p.page=14;
    p.lesson_passes=prior->lesson_passes;
    p.banked_beans=prior->banked_beans;
    p.earned_cards=prior->earned_cards;
    p.completed_maps=prior->completed_maps;
    p.house_points=prior->house_points;
    p.lesson_best=prior->lesson_best;
    p.lesson_points=prior->lesson_points;
    p.card_awarded=prior->card_awarded;
    p.card_taken=prior->card_taken;
    p.carried_stars=prior->carried_stars;
    *progress=std::move(p);
    return true;
}
void QuestScene::SkipOpening(){
    State& state=*state_;
    state.frontend.BeginGame();state.audio.StopDialogue();state.restoring=true;
    for(unsigned i=0;i<8000 && state.intro_cutscene.playing;++i)Advance(0.05F);
    state.restoring=false;
    // A skipped scene that ended on FadeOut clears, unless the level change that wanted the black is on its way.
    if(state.cutscene_fade.target()>0&&!state.travel_pending&&!state.challenge.complete&&state.challenge.pending_scenes.empty())state.cutscene_fade.Release();
    state.audio.ClearEffects();  // drop one-shots queued by the fast-forward
    HPVR_LOGI("[hpvr.quest.cutscene.skip] status=%s",state.intro_cutscene.playing?"FAILED":"COMPLETE");
}
void QuestScene::UpdateFrontEnd(const LocomotionInput& input,bool confirm,bool back,
                                const ViewPose& head,float yaw,const vrmenu::Input* vr_input){
    State& state=*state_;auto& front=state.frontend;
    const auto near_level=UseCollisionGrid(state);
    state.last_player=head.position;state.last_yaw=yaw;
    front.on_broom=FlownOnBroom(state.map_id)&&!IsCutscenePlaying();
    if(state.map_id==2||IsRemChaseMap(state.map_id)||IsFlyKeysMap(state.map_id)){  // shared broom input
        Matrix4 pose{};
        if(BuildRigidTransform(head,&pose)){
            if(IsFlyKeysMap(state.map_id))state.flykeys.head_forward_scene={-pose[8],-pose[9],-pose[10]};  // catch presentation
            state.broom.input.planar_forward={-pose[8],0,-pose[10]};
            const bool flying=!front.VrPanel(); // there the sticks choose rows
            state.broom.input.forward=flying&&input.move_active?input.move_y:0;
            state.broom.input.strafe=flying&&input.move_active?input.move_x:0;
            state.broom.input.vertical=flying&&input.turn_active?input.turn_y:0;
            state.broom.boost=flying&&input.sprint;
        }
    }
#if HPVR_ENABLE_QUIDDITCH_RUNTIME
    if(HasQuidditchMatch(state.map_id)){
        Matrix4 pose{};
        // Looking straight up or down keeps the last heading.
        if(BuildRigidTransform(head,&pose))if(const float level=std::hypot(pose[8],pose[10]);level>.2F)
            state.quidditch.head_forward={-pose[8]/level,0,-pose[10]/level};
        state.quidditch.climb_stick=input.turn_active&&!front.Visible()?input.turn_y:0;
    }
#endif
    // The confirm button is the GameBump "hit Malfoy" action.
    if(IsRemChaseMap(state.map_id)&&confirm&&!front.Visible()&&remchase::BumpPromptVisible(state.remchase.chase))
        state.remchase.action_pressed=true;
    // Without tracked hands the confirm button is the retail catch.
    if(IsFlyKeysMap(state.map_id)&&confirm&&!front.Visible()&&flykeys::CatchPromptVisible(state.flykeys.game))
        state.flykeys.action_pressed=true;
    const bool was_visible=front.Visible();
    const auto old_progress=front.progress;
    if(vr_input)front.vr_has_xy=vr_input->has_xy;
    const auto action=vr_input&&front.VrPanel()?front.VrInput(*vr_input):front.Input(input.move_active?input.move_y:0,confirm,back,input.move_active?input.move_x:0);
    switch(action){
    case FrontAction::StartSelectedLevel:{
        ProgressSave start{};
        if(!LevelSelectProgress(front.selected_map,&start)){front.ShowError("LEVEL PROGRESS PRESET IS NOT AVAILABLE");break;}
        state.travel_origin=old_progress;state.travel_progress=std::move(start);
        state.travel_slot=front.slot;state.travel_pending=true;state.travel_blocked=false;
        state.audio.StopDialogue();
        break;}
    case FrontAction::StartBroomPractice:{  // Lev_Tut2 without bInHubFlow; kPracticeSlot never saves
        ProgressSave start{};
        if(!LevelSelectProgress(kBroomstickTrainingMapId,&start)){front.ShowError("LEVEL PROGRESS PRESET IS NOT AVAILABLE");break;}
        state.travel_origin=old_progress;state.travel_progress=std::move(start);
        state.travel_slot=kPracticeSlot;state.travel_pending=true;state.travel_blocked=false;
        state.audio.StopDialogue();
        break;}
    case FrontAction::BeginLevel:
        front.BeginGame();ResumeLevelMusic();  // LevelInfo.Song, or the song this save was playing
        if(state.map_id==1&&front.progress.quest_stage==0&&!ChallengeActivated(front.progress,3606))StartChallengeScene(3606);
        if((state.map_id==2||IsRemChaseMap(state.map_id))&&state.broom.phase==0&&!state.intro_cutscene.playing)StartBroomScene(state.broom.replay?"replayintro":"intro",0);
#if HPVR_ENABLE_QUIDDITCH_RUNTIME // CutScene0 bLevelLoadStarts
        if(HasQuidditchMatch(state.map_id))StartQuidditchIntro(false);
#endif
        // CutScene.bLevelLoadStarts on every walking row (row 27 has no rewards flag); row 1 starts 3606 above.
        if(IsWalkingSpellMap(state.map_id)&&state.map_id!=1&&front.progress.quest_stage==0){
            front.progress.quest_stage=1;
            for(const auto& [ref,scene]:state.challenge.scenes)if(scene.play_on_load&&!ChallengeActivated(front.progress,ref)){
                StartChallengeScene(ref);break;
            }
        }
        break;
    case FrontAction::NewGame:
        if(state.map_id!=0){
            state.travel_origin=old_progress;state.travel_progress={};state.travel_slot=front.slot;
            state.travel_pending=true;state.travel_blocked=false;break;
        }
        state.lesson_finish_pending=false;state.first_step.Reset();state.exit_return={};
        state.jump={};state.jump_pending=false;
        state.climb={};
        front.progress={};front.progress.player=head.position;front.progress.yaw=yaw;
        if(front.Save()){front.BeginStory(0);state.intro_cutscene.playing=false;
            state.audio.StopDialogue();state.audio.SelectMusic(1);}
        break;
    case FrontAction::Continue:
        if(ContinueReloadsLevel(state.map_id,front.progress)){  // an ending row replays from a fresh load
            state.travel_origin=old_progress;
            state.travel_progress=front.progress;state.travel_slot=front.slot;state.travel_pending=true;state.travel_blocked=false;
        }else RestoreCurrentProgress();
        break;
    case FrontAction::ContinueTravel: // the between-level summary was dismissed.
        if(const auto* target=FindQuestMap(front.level_ui.summary.to_map))QueueLevelTravel(*target);
        break;
    case FrontAction::SaveMenu:
        SaveCheckpoint();state.audio.StopDialogue();state.audio.SelectMusic(0);break;
    case FrontAction::InterludeNext:InterludeInput(state,false);break;
    case FrontAction::RecenterView:state.recenter_wanted=true;break;
    case FrontAction::SkipLevel:SkipLevel();break;
    case FrontAction::EndGameNext:EndingInput(state);break;  // folio -> credits -> MAIN
    case FrontAction::SkipScene:
        if(front.screen==FrontScreen::Story&&front.story_interlude)InterludeInput(state,true);
        else if(front.paused==FrontScreen::Story)StartOpening();
        else if(IsCutscenePlaying())SkipOpening();
        break;
    default:break;
    }
    const bool moving=input.move_active&&std::hypot(input.move_x,input.move_y)>.2F;
    if(state.first_step.Update(state.map_id==0&&state.tracking_active&&!front.vr.welcome_seen&&!front.Visible()&&
        !IsCutscenePlaying()&&!state.restore_pending&&!state.jump.active&&!state.climb.active&&front.progress.phase==2,moving,head.position)){
        front.ShowNotice(false);state.front_anchor_valid=false;
        HPVR_LOGI("[hpvr.quest.welcome] notice=WELCOME trigger=FIRST_ACTUAL_STEP");
    }
    if(front.Visible()&&!was_visible)state.front_anchor_valid=false;
    if(!front.Visible()&&!front.debug_pinned)state.front_anchor_valid=false;
    state.audio.SetPresentationAudio(front.WorldVisible(),front.PausesAudio());
    // Lev3_Quid2's interiors exist only in cutscenes while the body stays on the
    // pitch: hear them from the cinematic camera (rig, else the authored camera position).
    std::array<float,3> cinematic{};const std::array<float,3>* camera=nullptr;
    if(quidditch::quid2::HasRetailPresentation(state.map_id)&&IsCutscenePlaying()){
        ViewPose rig;
        if(GetCinematicCameraPose(&rig,nullptr)){cinematic=rig.position;camera=&cinematic;}
        else if(state.intro_cutscene.camera_position_valid)camera=&state.intro_cutscene.camera_position;
    }
    const auto listener=quidditch::quid2::AmbientListener(state.map_id,IsCutscenePlaying(),camera,state.last_player);
    state.audio.SetEffectListener(listener); // positional one-shots
    // the world-audio mixer owns positional loops when it has emitters.
    if(!state.ambient_loop_emitters.empty()&&!state.world_audio.enabled){
        const auto gains=AmbientLoopGains<4>(state.ambient_loop_emitters,listener); // listener
        state.audio.SetAmbientLoopGain(gains[0]);
        for(std::size_t loop=1;loop<gains.size();++loop)state.audio.SetAmbientLoopGain(loop,gains[loop]);
    }
    state.audio_listener=listener;  // FlushWorldAudio of the quidditch rows
    if(state.map_id==3&&!state.world_audio.enabled){ // the mixer owns positional loops
        const auto distance=SubtractVector(state.last_player,state.ambient_position);
        const float gain=state.ambient_radius>0?std::clamp(1-std::sqrt(DotVector(distance,distance))/state.ambient_radius,0.0F,1.0F):0;
        state.audio.SetAmbientLoopGain(gain*gain*state.ambient_volume);
    }
}

void QuestScene::UpdateFrontPresentation(const ViewPose& rendered_head,const ViewPose* cinematic_rig,bool first_person,bool recapture){
    auto& state=*state_;
    // Shared center-eye pose, including the scripted rig. Presentation must not
    // replace the physical player position used by gameplay/checkpoints.
    if(state.tracking_active)(void)BuildRigidTransform(rendered_head,&state.effect_view_transform);
    // Snapes_Office plays far from the parked player: hear it from the cutscene camera.
    if(state.ending.active){state.ending.listener_valid=cinematic_rig!=nullptr;
        if(cinematic_rig){state.ending.listener=cinematic_rig->position;state.audio.SetEffectListener(state.ending.listener);}}
    const auto& front=state.frontend;
    if(!state.tracking_active||(!front.Visible()&&!front.debug_pinned))return;
    // Presentation only: never overwrite last_player/yaw with a spectator pose.
    state.front_anchor_valid=state.front_anchor.Update(rendered_head,cinematic_rig,first_person,
        recapture||!state.front_anchor_valid,front.FloatingPanel()||front.debug_pinned?.65F:1.0F,&state.front_transform);
}

void QuestScene::UpdatePlayerPose(const ViewPose& head,float yaw,const std::array<float,3>& capsule_center){
    if(std::isfinite(yaw)&&std::ranges::all_of(head.position,[](float v){return std::isfinite(v);})&&
       std::ranges::all_of(capsule_center,[](float v){return std::isfinite(v);})){
        // This is the post-locomotion pose, not the cutscene presentation pose.
        // Platform transport must add to this frame's walk, not overwrite it.
        state_->last_player=head.position;state_->last_yaw=yaw;
        state_->player_capsule=capsule_center;state_->player_capsule_valid=true;
    }
}
void QuestScene::UpdateHudPose(const ViewPose& head){
    if(BuildRigidTransform(head,&state_->hud_transform))
        for(unsigned i=0;i<3;++i)state_->hud_transform[12+i]-=2.5F*state_->hud_transform[8+i];
}
bool QuestScene::NeedsPhysicsTick() const{return state_->map_id!=0||state_->jump.active||state_->jump_pending||state_->climb.active;}
void QuestScene::UpdateJumpInput(bool held,float seconds){
    auto& state=*state_;state.physics_step=std::clamp(seconds,0.0F,0.05F);
    const bool allowed=state.map_id!=2&&!state.frontend.Visible()&&!IsCutscenePlaying()&&!state.climb.active&&state.death_time<0&&
        (!HasFluffyBoss(state.map_id)||state.fluffy_control.jump_allowed); // HarryL502.DoJump near Fluffy
    if(held&&!state.jump_down&&!allowed)HPVR_LOGI("[hpvr.quest.jump] status=NOT_ALLOWED menu=%d cutscene=%d climb=%d",state.frontend.Visible()?1:0,IsCutscenePlaying()?1:0,state.climb.active?1:0);
    state.jump_pending=allowed&&held&&!state.jump_down;state.jump_down=held;
}
void QuestScene::ResetMovementContinuity(){
    state_->wall_guard_valid=false;  // a teleport or recenter starts a new wall-guard segment
    if(state_->map_id==2){state_->broom.session.previous_valid=false;broom::ResetFlight(state_->broom.motion);}
}
void QuestScene::StartPickupFlight(std::int32_t actor_reference){
    auto& s=*state_;
    const auto bean=std::ranges::find_if(s.beans,[&](const auto& b){return b.actor_reference==actor_reference;});
    if(bean==s.beans.end()||(bean->kind!=0&&bean->kind!=3))return;
    if(s.pickup_flights.size()>=32)s.pickup_flights.erase(s.pickup_flights.begin());
    auto origin=BeanWorldPosition(*bean);
    if(bean->kind==3)for(unsigned axis=0;axis<3;++axis)origin[axis]=s.last_player[axis]-s.hud_transform[8+axis]*3.2F;
    s.pickup_flights.push_back({actor_reference,bean->first,bean->count,origin,bean->kind,0,bean->kind==3?.4F:.25F,
        s.bean_time*1.8F+bean->actor_reference});
}
void QuestScene::UpdateBasicCast(const ViewPose& wand,bool tracked,bool held,float seconds){
    auto& state=*state_;Matrix4 model{};
    const auto near_level=UseCollisionGrid(state);
    // The wand hand closing (trigger) on the presented key is the catch.
    if(IsFlyKeysMap(state.map_id)&&state.flykeys.loaded){
        auto& rt=state.flykeys;Matrix4 hand{};
        const bool hand_tracked=tracked&&BuildRigidTransform(wand,&hand);
        rt.hand_valid[0]=hand_tracked;
        if(hand_tracked){rt.hand_position[0]={hand[12],hand[13],hand[14]};rt.hands_age=0;}
        if(hand_tracked&&held&&!rt.hand_was_held[0])rt.hand_pressed[0]=true;
        rt.hand_was_held[0]=hand_tracked&&held;
    }
    // On the chess board the wand selects squares and never casts.
    if(!MapAllowsSpellInput(state.map_id,SpellInputPath::Basic)||(HasChessBoard(state.map_id)&&UpdateChessWand(wand,tracked,held))){
        state.basic_cast={};state.projectile={};
        state.aim_actor=0;state.wand_lock_actor=0;state.wand_lock_valid=false;
        state.wand_lock_point={};state.wand_was_held=held;state.wand_cast_consumed=held;
        state.voice_repeat.Cancel();state.voice_cast_this_hold=false;
        state.challenge.impact_actor=0;state.audio.SetWandDrawing(false);
        return;
    }
    const bool active=state.death_time<0&&!IsGestureLesson()&&BasicSpellGameplayAllowed(state.map_id,state.frontend.progress.quest_stage,state.challenge.complete)&&tracked&&state.tracking_active&&!state.frontend.Visible()&&!IsCutscenePlaying()&&BuildRigidTransform(wand,&model);
    const std::array<float,3> direction{-model[8],-model[9],-model[10]};
    const auto tip=AddVector({model[12],model[13],model[14]},ScaleVector(direction,0.34F));
    if(state.map_id==kHogwartsReturnMapId){
        const bool carrying=ReturnCarrying(state.return_duel);
        (void)UpdateReturnHand(state.return_duel,tip,direction,active,held);
        if(carrying){state.basic_cast={};state.aim_actor=0;state.wand_lock_valid=false;
            state.wand_cast_consumed=held;state.wand_was_held=held;state.voice_repeat.Cancel();
            state.audio.SetWandDrawing(false);return;}
    }
    if(HasCharmsScene(state.map_id))UpdateCharmsWand(tip,direction,active,held);
    if(HasFluffyBoss(state.map_id)){ // HarryL502 AltFire plays the flute once it replaced the wand
        state.fluffy_input={AddVector({model[12],model[13],model[14]},ScaleVector(direction,flute::kHandToMiddle-flute::kHalfLength)),
            AddVector({model[12],model[13],model[14]},ScaleVector(direction,flute::kHandToMiddle+flute::kHalfLength)),tracked&&state.tracking_active&&!state.frontend.Visible(),held};
        state.fx_props.hand_valid=active;if(active)state.fx_props.hand=model;
        if(state.fluffy.level.flute.equipped){state.basic_cast={};state.aim_actor=0;state.wand_lock_valid=false;
            state.wand_cast_consumed=held;state.wand_was_held=held;state.voice_repeat.Cancel();
            state.audio.SetWandDrawing(false);return;}
    }
    const bool manual=UsesGestureCasting(state.frontend.vr.casting_mode)&&CanCast();
    // Retain a target for the release frame: gesture dispatch follows this update.
    if(!state.wand_was_held&&!held){
        state.wand_lock_valid=false;state.wand_cast_consumed=false;state.voice_cast_this_hold=false;
    }
    if(state.wand_cast_mode!=state.frontend.vr.casting_mode||state.wand_voice_mode!=state.frontend.vr.voice_cast){
        state.wand_lock_valid=false;state.wand_cast_consumed=held;
        state.basic_cast.charging=false;state.basic_cast.require_release=true;
        state.wand_cast_mode=state.frontend.vr.casting_mode;
        state.wand_voice_mode=state.frontend.vr.voice_cast;
        state.voice_repeat.Cancel();state.voice_cast_this_hold=false;
    }
    state.wand_was_held=held;
    if(state.voice_repeat.Advance(active,held,state.audio.SpeechBusy(),state.projectile.flying,seconds))
        state.wand_cast_consumed=false;
    // Classic aim remains live even with speech enabled. Voice dispatch captures
    // its target only when a complete incantation has been recognized.
    const bool capture_target=manual;
    if(state.wand_lock_valid)for(const auto& actor:state.character_draws)if(actor.actor_reference==state.wand_lock_actor){
        if(!actor.enabled||actor.collision_disabled){state.wand_lock_valid=false;state.aim_actor=0;break;}
        FollowTargetOffset(state.wand_lock_point,state.aim_minimum,state.aim_maximum,
                           state.wand_lock_actor_offset,actor.cutscene_offset);
        break;
    }
    const bool locked=capture_target&&state.wand_lock_valid;
    float distance=24;std::optional<float> world_hit;  // the same ray decides the aim and the target
    if(!active){state.aim_actor=0;state.wand_lock_valid=false;state.wand_cast_consumed=held;}
    const bool aiming=held||state.basic_cast.charging;
    if(active&&aiming&&!locked&&!state.wand_cast_consumed){
        state.aim_actor=0;
        world_hit=block_volumes::RayDistance(state.block_volumes,tip,direction,BasicRayDistance(state.collision_triangles,tip,direction));
        distance=*world_hit;
        if(state.map_id==0)distance=std::min(distance,BasicRayDistance(state.prop_aim_triangles,tip,direction));
        for(const auto& actor:state.character_draws){
            if(!actor.enabled||actor.child_template||actor.player)continue;
            auto center=AddVector(actor.collision_center,actor.cutscene_offset);
            std::array<float,3> low{center[0]-actor.collision_radius,
                actor.collision_min_y+actor.cutscene_offset[1],center[2]-actor.collision_radius};
            std::array<float,3> high{center[0]+actor.collision_radius,
                actor.collision_max_y+actor.cutscene_offset[1],center[2]+actor.collision_radius};
            if(const auto* c=FindRetailAimCylinder(state.retail_aim_cylinders,actor.actor_reference)){  // retail TraceActors
                if(!c->blocks)continue;low=AddVector(c->minimum,actor.cutscene_offset);high=AddVector(c->maximum,actor.cutscene_offset);}
            float near=0,far=distance;bool hit=true;
            for(unsigned axis=0;axis<3;++axis){
                if(std::abs(direction[axis])<1e-6F){if(tip[axis]<low[axis]||tip[axis]>high[axis])hit=false;}
                else {float a=(low[axis]-tip[axis])/direction[axis],b=(high[axis]-tip[axis])/direction[axis];
                    if(a>b)std::swap(a,b);near=std::max(near,a);far=std::min(far,b);}
            }
            if(hit&&far>=near&&far>0)distance=std::min(distance,near);
        }
    }
    if(active&&aiming&&!locked&&!state.wand_cast_consumed&&IsWalkingSpellMap(state.map_id)&&!state.charms.held_block){
        float target_distance=24;
        const auto target=FindChallengeSpellTarget(tip,direction,&target_distance,&state.aim_minimum,&state.aim_maximum,
            HPVR_PERF_SWITCH("cpu1",1)?world_hit:std::nullopt);
        if(target&&target_distance<=distance+.03F){state.aim_actor=target;distance=target_distance;}
    }
    auto aim=AddVector(tip,ScaleVector(direction,std::max(0.02F,distance-0.025F)));
    if(locked)aim=state.wand_lock_point;
    // Sweeping empty space is ordinary aiming. The stroke starts only on
    // acquisition of an eligible Flipendo object, never on trigger-down alone.
    if(active&&capture_target&&held&&!locked&&!state.wand_cast_consumed&&
       !state.basic_cast.require_release&&state.aim_actor>0){
        state.wand_lock_valid=true;state.wand_lock_actor=state.aim_actor;state.wand_lock_point=aim;
        state.wand_lock_actor_offset={};
        for(const auto& actor:state.character_draws)if(actor.actor_reference==state.aim_actor){
            state.wand_lock_actor_offset=actor.cutscene_offset;break;
        }
    }
    if(!manual&&active&&aiming)state.basic_cast.aim=aim;
    if(state.basic_cast.Observe(active,held,tip,aim,seconds)){
        if(state.wand_cast_consumed||state.voice_cast_this_hold||(manual&&state.wand_lock_valid)){
            state.basic_cast.flying=false;return;
        }
        if(IsWalkingSpellMap(state.map_id)&&state.aim_actor){
            std::array<float,3> launch_direction{};
            if(NormalizeVector(SubtractVector(state.basic_cast.destination,tip),&launch_direction)||
               NormalizeVector(direction,&launch_direction))  // tip inside the target
                LaunchChallengeSpell(tip,launch_direction,tip,++state.automatic_cast_serial);
            return;
        }
        state.audio.PlayBasicCast();
        HPVR_LOGI("[hpvr.quest.basic_cast] status=CAST spell=spellnone sound=spell_dud damage=NONE");
    }
}
void QuestScene::SetWandDrawing(const bool drawing) {
    state_->audio.SetWandDrawing(MapAllowsSpellInput(state_->map_id,SpellInputPath::Basic)&&
        ((drawing && CanCast())||state_->basic_cast.charging));
}

void QuestScene::AdvanceIntroCutscene(const float delta_seconds) {
    State& state = *state_;
    IntroCutscene& scene = state.intro_cutscene;
    if (!scene.playing || !std::isfinite(delta_seconds) ||
        delta_seconds <= 0.0F) return;
    const float step = std::min(delta_seconds, 0.05F);
    const auto location_for = [&scene](const std::string& alias)
        -> const CutsceneLocation* {
        const auto folded = AsciiFold(alias);
        const auto found = std::ranges::find_if(
            scene.locations, [&folded](const auto& location) {
                return AsciiFold(location.alias) == folded;
            });
        return found == scene.locations.end() ? nullptr : &*found;
    };
    const auto character_for = [&state](const std::int32_t actor_reference)
        -> CharacterDraw* {
        const auto found = std::ranges::find_if(
            state.character_draws, [actor_reference](const auto& draw) {
                return draw.actor_reference == actor_reference;
            });
        return found == state.character_draws.end() ? nullptr : &*found;
    };
    const auto set_track_position = [&scene, &state, &character_for](
        CutsceneTrack& track, const std::array<float, 3>& position) {
        track.position = position;
        if (track.camera) {
            scene.camera_position = position;
            scene.camera_position_valid = true;
            return;
        }
        if (auto* character = character_for(track.actor_reference)) {
            auto grounded=AddVector(character->base_origin,character->cutscene_offset);
            const auto track_class=AsciiFold(character->class_name);
            // BroomHarry and BroomDraco fly their Intro/Win marks too.
            if(KeepsCutsceneHeight(character->flying,track_class)||((state.map_id==2||IsRemChaseMap(state.map_id)||IsFlyKeysMap(state.map_id))&&(track_class=="harrypotter.broomharry"||track_class=="tut2.broomhooch"||
               (IsRemChaseMap(state.map_id)&&track_class=="hub2.broomdraco"))))grounded=position;
            else if(track.retail_moveto)  // above a stair step: airborne, gravity drops it (SnareCastGravity)
                grounded=SnareCastSupport(state.collision_triangles,position);
            else if(!GroundScriptActor(state.collision_triangles,grounded,position,track.moving,&grounded)&&!std::exchange(track.unsupported,true))
                HPVR_LOGI("[hpvr.quest.cutscene.ground] status=NO_SUPPORT actor_ref=%d",track.actor_reference);  // once per track
            track.position=grounded;
            for (std::size_t axis = 0; axis < 3; ++axis) {
                character->cutscene_offset[axis] =
                    grounded[axis] - character->base_origin[axis];
            }
            const auto target_index = static_cast<std::size_t>(
                character - state.character_draws.data());
            if (!state.spell_targets.SetSceneOffset(
                    target_index, character->cutscene_offset)) {
                HPVR_LOGE(
                    "[hpvr.quest.cutscene.move] status=TARGET_OFFSET_REJECTED "
                    "actor_ref=%d",
                    character->actor_reference);
            }
        } else for(auto& e:state.world_fx.emitters)if(e.actor_reference==track.actor_reference)particle_fx::MoveEmitter(e,position,state.world_fx.clock);  // Lev2_fire1 Fire8, leaving its particles behind
    };
    const auto track_position = [&scene](
        const CutsceneTrack& track) {
        if (track.camera && scene.camera_position_valid) {
            return scene.camera_position;
        }
        return track.position;
    };
    constexpr std::array<std::string_view, 5> kDialogueNames{{
        "111dumbledoreinfo1", "111dumbledoreinfo2",
        "111dumbledoreinfo3", "111dumbledoreinfo4", "dumbledore_01"}};
    const auto dialogue_index = [&kDialogueNames,&state](const std::string& value)
        -> std::optional<std::size_t> {
        auto folded = dialogue::Argument(value);
        if(const auto alias=state.frontend.assets.dialogue_aliases.find(folded);alias!=state.frontend.assets.dialogue_aliases.end())
            folded=AsciiFold(alias->second);
        std::size_t audio_index=FirstGameplayDialogueIndex(state.frontend.assets);
        for(std::size_t i=0;i<state.frontend.assets.gameplay_audio.size();++i){
            if(i==1)continue;
            if(AsciiFold(state.frontend.assets.gameplay_audio[i].object_name)==folded)return audio_index;
            ++audio_index;
        }
        for (std::size_t index = 0; index < kDialogueNames.size(); ++index) {
            if (folded == kDialogueNames[index]) return index;
        }
        return std::nullopt;
    };

    bool all_finished = true;
    for (auto& track : scene.tracks) {
        if(track.finished&&track.actor_reference==1348&&scene.object_name=="cutscene51"&&!scene.cues.contains("ron_lead_started")){
            auto lead=state.ron_lead;ResumeRonLead(lead,state.character_draws);
            track=lead.tracks.front();scene.cues.insert("ron_lead_started");
            for(const auto& loc:lead.locations)if(std::ranges::none_of(scene.locations,[&](const auto& old){return AsciiFold(old.alias)==AsciiFold(loc.alias);}))scene.locations.push_back(loc);
        }
        AdvanceRetailTalk(track,state.character_draws); // one-shot talk/animate clips (HF2)
        AdvanceCutsceneTalk(track,character_for(track.actor_reference)); // CutDoTalk start/end clips
        if (track.finished) continue;
        all_finished = false;
        if(track.retail_moveto&&!track.camera){  // retail baseChar z: zone gravity while unsupported
            std::array<float,3> fallen{};
            if(SnareCastGravity(track,state.collision_triangles,step,&fallen))set_track_position(track,fallen);
            if(track.moving)track.move_start[1]=track.move_target[1]=track.position[1];  // Moveto is horizontal only
        }
        if (track.moving) {
            track.move_seconds = std::min(
                track.move_duration_seconds, track.move_seconds + step);
            const float phase = track.move_duration_seconds > 0.0F
                ? track.move_seconds / track.move_duration_seconds : 1.0F;
            const float smooth = track.camera&&UsesRetailCutsceneCamera(state.map_id)  // BaseCam throttleTrack
                ? campaign_flow::CameraLegShare(phase,CutsceneLegMetres(track),scene.camera_prox) : track.camera
                ? phase * phase * (3.0F - 2.0F * phase) : phase;
            std::array<float, 3> position{};
            for (std::size_t axis = 0; axis < 3; ++axis) {
                position[axis] = track.move_start[axis] +
                    (track.move_target[axis] - track.move_start[axis]) *
                        smooth;
            }
            set_track_position(track, position);
            if (phase < 1.0F) continue;
            track.moving = false;
            // The owned bean conversation leaves George in a waiting state
            // after his approach. Restore that state's attention to Harry.
            if(scene.object_name=="cutscene55"&&track.actor_reference==1326&&!scene.cues.contains("cutend"))
                if(auto* actor=character_for(track.actor_reference))if(const auto* target=location_for("hploc")){
                    const auto d=SubtractVector(target->position,track.position);
                    actor->desired_yaw=std::atan2(d[0],d[2]);
                }
            HPVR_LOGI(
                "[hpvr.quest.cutscene.move] status=ARRIVED cast=%s "
                "command=%zu",
                track.alias.c_str(), track.next_command);
        }
        if(track.dialogue_waiting&&!state.restoring){
            if(!state.audio.DialogueFinished(track.dialogue_index))continue;
            track.delay_seconds=0;
            // DeliverDialog/DoEmoteLine hold the track 0.5 s (emote 1.25 s) past the clip.
            if(track.retail_pacing&&track.line_tail>0){track.delay_seconds=std::exchange(track.line_tail,0.F);track.dialogue_waiting=false;}
        }
        if (track.delay_seconds > 0.0F) {
            track.delay_seconds = std::max(0.0F,
                                           track.delay_seconds - step);
            if (track.delay_seconds > 0.0F) continue;
        }
        if(track.dialogue_waiting||track.speaking||track.animating){
                if (auto* actor = character_for(track.speaking?track.speaking_actor:track.actor_reference)) {
                    if(!(track.speaking&&EndRetailTalk(track,*actor))&&!EndCutsceneTalk(track,*actor)){ // CutTalkEndAnim first (HF2); CutTalkEndAnim before CutIdleAnim (HF3)
                    actor->active_clip = actor->clips.contains(track.idle_clip)?track.idle_clip:"breathe";
                    // Lev5_Chess: back to the speaker's own CutIdleAnim (Ron stays on the ground).
                    if(HasChessBoard(state.map_id))for(const auto& speaker:scene.tracks)
                        if(!speaker.camera&&speaker.actor_reference==actor->actor_reference&&actor->clips.contains(speaker.idle_clip)){actor->active_clip=speaker.idle_clip;break;}
                    actor->animation_time = 0.0F;}
                }
                track.speaking = track.animating = false;
                track.dialogue_waiting=false;
        }
        if (!track.waiting_for.empty()) {
            if (!scene.cues.contains(dialogue::CueKey(track.waiting_for))) continue;
            track.waiting_for.clear();
        }

        constexpr std::size_t kMaximumImmediateCommandsPerFrame = 12;
        for (std::size_t immediate = 0;
             immediate < kMaximumImmediateCommandsPerFrame;
             ++immediate) {
            if (track.next_command >= track.commands.size()) {
                track.finished = true;
                break;
            }
            const std::size_t command_index = track.next_command++;
            const std::string line = track.commands[command_index];
            if (line.empty()) continue;
            const auto separator = line.find(' ');
            const std::string op = AsciiFold(line.substr(0, separator));
            const std::string argument = separator == std::string::npos
                ? std::string{} : line.substr(separator + 1U);
            ++scene.executed_commands;
            HPVR_LOGI(
                "[hpvr.quest.cutscene.command] cast=%s index=%zu op=%s "
                "arg=%s",
                track.alias.c_str(), command_index, op.c_str(),
                argument.c_str());

            if (op == "none") continue;
            // FadeOut/FadeIn, the bridge teleport, ChangeLevel.
            if(state.dungeon.active&&!state.restoring)DungeonCutsceneCommand(state.dungeon,state.challenge.active_scene,
                track.actor_reference==state.harry_actor,op,argument);
            if(op=="preface" || (track.camera && (op=="face"||op=="turnto"))){
                scene.camera_target=AsciiFold(argument);continue;
            }
            if (op == "capture") {
                if (track.camera) scene.camera_active = true;
                if(track.actor_reference==state.harry_actor){scene.harry_released=false;RetailCutIdleCapture(state);}  // CutIdleing MoveSmooth
                continue;
            }
            if (op == "release") {
                if(state.map_id==3&&scene.object_name=="cutscene7"&&track.actor_reference==state.harry_actor){
                    const bool professor_moving=std::ranges::any_of(scene.tracks,[](const auto& t){return t.actor_reference==565&&!t.finished;});
                    const float wait=professor_moving?.05F:CloseCharmsDoors(state.doors,"aloroom2",true);
                    if(wait>0){track.next_command=command_index;track.delay_seconds=wait;break;}
                    RememberChallengeEvent(state.frontend.progress,1544);
                    RememberChallengeEvent(state.frontend.progress,1814);
                }
                if(state.map_id==3&&scene.object_name=="cutscene5"&&track.actor_reference==state.harry_actor){
                    const float wait=CloseCharmsEntryDoors(state.doors);
                    if(wait>0){track.next_command=command_index;track.delay_seconds=wait;break;}
                    // The first-person entry performed both one-shot contacts.
                    // Do not replay their toggles when player control returns.
                    RememberChallengeEvent(state.frontend.progress,1539);
                    RememberChallengeEvent(state.frontend.progress,1485);
                }
                if (track.camera) scene.camera_active = false;
                if(track.actor_reference==state.harry_actor)scene.harry_released=true;
                continue;
            }
            if (op == "cue") {
                scene.cues.insert(dialogue::CueKey(argument));
                if(scene.object_name=="cutscene52"&&AsciiFold(argument)=="rongone"){
                    for(auto& door:state.doors)if(door.tag=="fgsec1"&&!door.opening){
                        door.opening=true;
                        if(!state.restoring)if(auto i=GameplayDialogueIndex(state.frontend.assets,"stone_door_long"))
                            (void)state.audio.PlayWorldEffect(*i,.65F);
                        HPVR_LOGI("[hpvr.quest.secret] status=OPENING source=TWINS_DEPART event=FGsec1");
                    }
                }
                continue;
            }
            if (op == "waitfor") {
                if (!scene.cues.contains(dialogue::CueKey(argument))) {
                    track.waiting_for = argument;
                    break;
                }
                continue;
            }
            if (op == "sleep") {
                try {
                    track.delay_seconds = std::max(0.0F,
                                                   std::stof(argument));
                } catch (...) {
                    track.delay_seconds = 0.0F;
                }
                if (track.delay_seconds > 0.0F) break;
                continue;
            }
            if (op == "camspeed") {
                try {
                    scene.camera_speed_set = true;
                    scene.camera_speed = std::clamp(
                        std::stof(argument), 0.05F, 2.0F);
                } catch (...) {
                    scene.camera_speed = 0.2F;
                }
                continue;
            }
            if (op == "camprox") {
                try { if(track.camera)scene.camera_prox = std::clamp(std::stof(argument), 1.0F, 4096.0F); } catch (...) {}
                continue;
            }
            if (op == "goto" || op == "teleport") {
                if(state.map_id==1&&scene.object_name=="cutscene50"&&AsciiFold(argument)=="outq"){
                    if(auto* actor=character_for(track.actor_reference))actor->enabled=false;
                    continue;
                }
                if (const auto* target = location_for(argument)) {
                    if(creature_cast::TeleportCreature(state.creatures,state.character_draws,track,target->position))continue;
                    set_track_position(track, target->position);
                    if(auto* ch=track.camera?nullptr:character_for(track.actor_reference);ch&&TeleportFellShort(track.position,target->position)){
                        track.position=RetailTeleportSpot(state.collision_triangles,target->position);
                        ch->cutscene_offset=SubtractVector(track.position,ch->base_origin);
                        (void)state.spell_targets.SetSceneOffset(static_cast<std::size_t>(ch-state.character_draws.data()),ch->cutscene_offset);
                        HPVR_LOGI("[hpvr.quest.cutscene.teleport] status=RETAIL_SETLOCATION actor_ref=%d mark=%s pos=%.2f,%.2f,%.2f",
                                  track.actor_reference,argument.c_str(),track.position[0],track.position[1],track.position[2]);
                    }
                    if(state.map_id==1&&scene.object_name=="cutscene50"&&AsciiFold(argument)=="newqloc")
                        SetBridgeProfessor(state.character_draws,true);
                }
                continue;
            }
            if (op == "moveto") {
                // first-person Lev2_HogFront opening: Harry stays at PlayerStart
                // instead of walking back into the castle door (see SkipsFirstPersonOpeningWalk).
                if(state.frontend.vr.first_person_cutscenes&&track.actor_reference==state.harry_actor&&
                   SkipsFirstPersonOpeningWalk(state.map_id,state.grounds,scene)&&
                   IsOpeningWalkCommand(track,command_index))continue;
                if(HasGroundsRuntime(state.map_id)){const float wait=GroundsCrossingDelay(scene,track,state.doors);
                    if(wait>0){track.next_command=command_index;track.delay_seconds=wait;break;}}
                const auto* target = location_for(argument);
                if (target == nullptr) continue;
                if(track.camera&&UsesRetailCutsceneCamera(state.map_id))SeedRetailCutsceneCamera(scene,state.last_player,state.last_yaw);
                track.move_start = track_position(track);
                track.move_target = target->position;
                const auto delta = SubtractVector(track.move_target,
                                                  track.move_start);
                if (auto* actor = character_for(track.actor_reference)) {
                    const bool running=state.map_id==1?AsciiFold(actor->class_name)!="tut1.tut1quirrell":
                        actor->actor_reference!=1672&&actor->actor_reference!=1510&&actor->actor_reference!=777;
                    const std::string requested=track.walk_clip.empty()?
                        (actor->clips.contains("nevilleremeberallwalk")?"nevilleremeberallwalk":running?"run":"walk"):track.walk_clip;
                    const std::string clip=actor->clips.contains(requested)?requested:
                        actor->clips.contains("walk")?"walk":"breathe";
                    if(actor->active_clip!=clip){actor->active_clip=clip;actor->animation_time=0.0F;}
                    actor->animation_loop=true;
                    if (std::hypot(delta[0], delta[2]) > 0.001F)
                        actor->desired_yaw = std::atan2(delta[0], delta[2]);
                }
                const float distance = std::sqrt(
                    delta[0] * delta[0] + delta[1] * delta[1] +
                    delta[2] * delta[2]);
                const float speed = track.camera
                    ? std::max(0.6F, scene.camera_speed * 10.0F) :
                    track.walk_speed>0?track.walk_speed: // bound GroundSpeed (row 10 cast)
                    track.move_speed_mps>0?track.move_speed_mps:  // GroundSpeed (placed or baseChar default)
                    (character_for(track.actor_reference)&&character_for(track.actor_reference)->active_clip=="run"?4.6F:state.map_id==1?3.0F:1.46F);
                track.move_duration_seconds = std::clamp(
                    distance / speed, 0.05F, 60.0F);
                if(track.camera&&UsesRetailCutsceneCamera(state.map_id))  // BaseCam throttleTrack
                    track.move_duration_seconds=campaign_flow::CameraLegSeconds(distance,scene.camera_speed_set?scene.camera_speed:1.0F,scene.camera_prox);
                if(const float retail=RetailMoveSeconds(track,std::hypot(delta[0],delta[2]));retail>0)track.move_duration_seconds=retail; // GroundSpeed (HF2)
                if(track.retail_moveto){  // SetupMoveTo: dest.z=curLoc.z, horizontal at GroundSpeed
                    track.move_target[1]=track.move_start[1];
                    track.move_duration_seconds=std::min(SnareMovetoSeconds(track,delta),60.0F);
                }
                track.move_seconds = 0.0F;
                track.moving = true;
                break;
            }
            if (dialogue::SpeechCommand(op)&&(op!="emote"||state.map_id==kHogwartsReturnMapId||HasGroundsRuntime(state.map_id)||
                state.map_id==hogfront3::kMapId||
                HasDungeonRuntime(state.map_id)/* Snape's Emote TalkNeg */||
                HasFire1Runtime(state.map_id)/* Hagrid's EMOTE (Wave) <HAG_010> */)) {
                const auto index = dialogue_index(argument);
                const bool over=std::ranges::any_of(scene.tracks,[&](const auto& t){return &t!=&track&&t.dialogue_waiting;});  // two speakers at once
                if (index.has_value() && (state.restoring || state.audio.PlayDialogue(*index,over))) {
                    track.delay_seconds = std::max(
                        0.25F,
                        state.audio.DialogueDurationSeconds(*index));
                    ++scene.spoken_lines;
                    track.dialogue_waiting=true;track.dialogue_index=*index;
                    track.speaking_actor=CutsceneSpeaker(scene,track,op);
                    if (auto* actor = character_for(track.speaking_actor); actor && op!="say") {
                        if(actor->actor_reference==1329||actor->actor_reference==1326){
                            for(const auto& harry:scene.tracks)if(harry.actor_reference==state.harry_actor){
                                const auto d=SubtractVector(harry.position,AddVector(actor->base_origin,actor->cutscene_offset));
                                actor->yaw=actor->desired_yaw=std::atan2(d[0],d[2]);
                            }
                        }
                        actor->active_clip = actor->clips.contains("talk2")?"talk2":
                            actor->clips.contains("talk1")?"talk1":"breathe";
                        // The speaker's own CutTalkAnim (BindCutsceneCast), Snape's lines on row 18 included.
                        if(track.retail_pacing&&actor->actor_reference==track.actor_reference&&!track.talk_clip.empty()&&actor->clips.contains(track.talk_clip))actor->active_clip=track.talk_clip;
                        // Sneak2 story cast: CutTalkAnim (BindSneakStoryCastClips).
                        if(IsSneakQuestMap(state.map_id)&&!track.talk_clip.empty()&&actor->clips.contains(track.talk_clip))actor->active_clip=track.talk_clip;
                        if(HasGroundsRuntime(state.map_id)||state.map_id==hogfront3::kMapId||HasFire1Runtime(state.map_id)){
                            auto clip=track.talk_clip;
                            if(op=="emote"){const auto a=argument.find('('),b=argument.find(')');
                                if(a!=std::string::npos&&b>a)clip=GroundsClip(argument.substr(a+1,b-a-1));}
                            if(actor->clips.contains(clip))actor->active_clip=clip;
                        }
                        if(HasDungeonRuntime(state.map_id)){  // Snape: CutTalkAnim talk_loop, Emote (TalkNeg) -> Emotes[].LoopAnim
                            const auto emote=op=="emote"?emotes::ParseEmoteLine(argument).name:std::string{};
                            if(const auto clip=DungeonSpeechClip(state.dungeon,actor->actor_reference,emote);actor->clips.contains(clip))actor->active_clip=clip;
                        }
                        // Lev5_Chess: the speaker's baseChar CutTalkAnim (Ron's ongroundtalk), BindChessCutAnims.
                        if(HasChessBoard(state.map_id))for(const auto& speaker:scene.tracks)
                            if(!speaker.camera&&speaker.actor_reference==actor->actor_reference&&actor->clips.contains(speaker.talk_clip)){actor->active_clip=speaker.talk_clip;break;}
                        actor->animation_time = 0.0F;
                        if(op=="talk")BeginCutsceneTalk(track,*actor); // CutTalkStartAnim (no-op unless bound)
                        track.speaking = true;
                        if(op!="emote")BeginRetailTalk(track,*actor); // CutTalkStartAnim (HF2)
                        else BeginRetailEmote(track,*actor,state.cutscene_emotes,emotes::ParseEmoteLine(argument).name);
                    }
                    if(track.retail_pacing)track.line_tail=cutscene_pacing::LineTailSeconds(op);
                    HPVR_LOGI(
                        "[hpvr.quest.cutscene.dialogue] status=PLAY cast=%s "
                        "line=%s duration_s=%.3f",
                        track.alias.c_str(), argument.c_str(),
                        track.delay_seconds);
                    break;
                }
                // Literal TALK text keeps retail's 3 s pacing, voiceless.
                if(!index.has_value()&&op!="emote"&&BeginLiteralCutsceneLine(scene,track,op,argument,state.character_draws)){
                    HPVR_LOGI("[hpvr.quest.cutscene.dialogue] status=LITERAL cast=%s duration_s=%.3f",track.alias.c_str(),track.delay_seconds);
                    // Retail shows the Localize-miss text as the subtitle.
                    if(!state.restoring)(void)ShowSubtitle(subtitles::Channel::Dialogue,subtitles::CutsceneLineText(state.subtitle_strings,argument),
                        track.delay_seconds,subtitles::Source::Literal);
                    break;
                }
                continue;
            }
            if (op == "trigger") {
                if(state.map_id==2){DispatchBroomEvent(argument);continue;}
                // GameReferee/Remembrall drive the chase; the rest are map events.
                if(IsRemChaseMap(state.map_id)){
                    if(!RemChaseCutsceneTrigger(state.remchase,argument))(void)state.challenge.graph.Dispatch(AsciiFold(argument));
                    continue;
                }
#if HPVR_ENABLE_QUIDDITCH_RUNTIME // Trigger GameReferee/Snitch/Bludger
                if(HasQuidditchMatch(state.map_id)){DispatchQuidditchEvent(argument);continue;}
#endif
                // GameReferee drives the referee; CamMover/StartMusic/ExitDoors are map events.
                if(IsFlyKeysMap(state.map_id)){
                    if(!FlyKeysCutsceneTrigger(state.flykeys,argument))(void)state.challenge.graph.Dispatch(AsciiFold(argument));
                    continue;
                }
                if(state.map_id==kHogwartsReturnMapId&&LaunchReturnOwl(state.hogwarts_return,state.character_draws,AsciiFold(argument)))continue;
                if(!AcceptLev3IntroTrigger(state.lev3_intro,argument))continue;  // FireplaceFire lockout
                if(HasTrollChase(state.map_id))state.troll.pending_tags.push_back(AsciiFold(argument));  // TrollChapter::OnEvent
                if(IsSneakQuestMap(state.map_id)&&!state.restoring)(void)TriggerHub4Peeves(state.hub4_peeves,AsciiFold(argument),&scene);  // CutScene5 Trigger peeves
                if(const auto walk=state.restoring?0:TriggerPathWalks(state.path_walks,AsciiFold(argument));walk)RememberChallengeEvent(state.frontend.progress,walk);
                if(IsWalkingSpellMap(state.map_id)){(void)state.challenge.graph.Dispatch(argument);continue;}
                if(AsciiFold(argument)=="spawnwizardcard"){
                    // Tut1Fred3 salePrice 25 (AddBeans(-25)), once: saves that already own the card are not charged.
                    const unsigned beans_before=state.frontend.ReportValue(0);
                    if(!std::exchange(state.frontend.progress.card_awarded,true))state.frontend.progress.spent_beans+=25;
                    SaveCheckpoint();
                    HPVR_LOGI("[hpvr.quest.reward] status=CARD_AWARDED beans_required=25 beans_before=%u beans_after=%u",beans_before,state.frontend.ReportValue(0));
                }
                if(AsciiFold(argument)=="fgsec2"&&!state.frontend.progress.card_awarded)continue;
                EmitChildEvent(state.children, state.doors, state.collision_triangles, argument);
                SettleTutorialDoorEvent(state.doors,AsciiFold(argument),AsciiFold(scene.object_name));
                DispatchMapZeroAudio(AsciiFold(argument));  // MusicEvents, SpecialEvents, WarnTriggers
                HPVR_LOGI(
                    "[hpvr.quest.cutscene.event] status=BROADCAST event=%s",
                    argument.c_str());
                continue;
            }
            if(op=="changelevel"){
#if HPVR_ENABLE_QUIDDITCH_RUNTIME // CutScene4 ChangeLevel Lev4_Sneak -> travel
                if(quidditch::IsQuidditchRuntimeMap(state.map_id))OnQuidditchChangeLevel(argument);
#endif
                // This is the boundary to the next owned map, not another waiting cue.
                scene.cues.insert("cutend");scene.harry_released=true;scene.camera_active=false;
                track.finished=true;
                if(auto* actor=character_for(track.actor_reference))actor->active_clip="breathe";
                if(IsWalkingSpellMap(state.map_id)||HasQuidditchMatch(state.map_id)){state.challenge.complete=true;state.challenge.next_level=QuestLevelStem(argument);}
                if(IsBroomMap(state.map_id))state.broom.complete=true;
                if(IsRemChaseMap(state.map_id)){  // Win cutscene exit
                    auto stem=AsciiFold(argument);if(stem.ends_with(".unr"))stem.resize(stem.size()-4);
                    state.remchase.next_stem=stem;state.remchase.travel_requested=true;
                }
                if(IsFlyKeysMap(state.map_id)){  // Win cutscene exit (Lev5_chess -> lev5_chess)
                    state.flykeys.next_stem=QuestLevelStem(argument);state.flykeys.travel_requested=true;
                }
                HPVR_LOGI("[hpvr.quest.lesson] status=LEARNED next_map=%s travel=%s",argument.c_str(),state.map_id==0?"QUEUED_AFTER_SCENE":"NEXT_MAP_BOUNDARY");
                break;
            }
            if (op == "face" || op == "turnto") {
                auto* actor = character_for(track.actor_reference);
                const auto* target = location_for(argument);
                std::optional<std::array<float,3>> target_position;
                if(target)target_position=target->position;
                else for(const auto& cast:scene.tracks)
                    if(AsciiFold(cast.alias)==AsciiFold(argument)||
                       (AsciiFold(argument)=="harry"&&cast.actor_reference==state.harry_actor))target_position=track_position(cast);
                if (actor != nullptr && target_position.has_value()) {
                    const auto delta = SubtractVector(*target_position, track_position(track));
                    actor->desired_yaw = std::atan2(delta[0], delta[2]);
                    if (op == "face") actor->yaw = actor->desired_yaw;
                    else { track.delay_seconds = cutscene_cast::TurnSeconds(actor->yaw,actor->desired_yaw); break; }  // RotationRate
                }
                continue;
            }
            if (op == "animate") {
                auto* actor = character_for(track.actor_reference);
                const auto name = AsciiFold(argument);
                if(actor&&actor->actor_reference==1296&&(name=="intro1"||name=="intro2")){
                    for(const auto& harry:scene.tracks)if(harry.actor_reference==state.harry_actor){
                        const auto d=SubtractVector(harry.position,track.position);
                        actor->yaw=actor->desired_yaw=std::atan2(d[0],d[2]);
                    }
                }
                if (actor != nullptr && actor->clips.contains(name)) {
                    actor->active_clip = name;
                    actor->animation_time = 0.0F;
                    // ANIMATE is asynchronous; SLEEP and WAITFOR set pacing.
                    BeginRetailAnimate(track,*actor); // CutAnimating plays once, then CutIdle (HF2)
                }
                continue;
            }
            if(op=="setidle"||op=="setwalk"){
                if(auto* actor=character_for(track.actor_reference)){
                    auto name=AsciiFold(argument);if(name=="breath")name="breathe";
                    if(actor->clips.contains(name)){if(op=="setidle"){track.idle_clip=name;actor->active_clip=name;}else track.walk_clip=name;}
                }continue;
            }
            // PlayerPawn.ClientFadeIn/ClientFadeOut: one owner for every row.
            if(state.cutscene_fade.Apply(op,argument))continue;
            if(op=="camrestore"||op=="restore"){  // BaseCam: back to the player's view, as Release
                if(track.camera)scene.camera_active=false;
                continue;
            }
            // `rem` is the authors' comment; CutScene.uc has no
            // `sound` or `text` command (nothing plays in retail either).
            if (op == "preface" || op == "emote" || op == "camprox" || op == "rem" || op == "sound" || op == "text") {
                continue;
            }
            // CutScene.uc drops a line it does not know; the maps
            // ship several typos (jizzap, NOEN, Camrpox, PictureClose).
            HPVR_LOGI("[hpvr.quest.cutscene.command] status=IGNORED op=%s",op.c_str());
        }
        if(!track.moving)if(auto* actor=character_for(track.actor_reference))
            if(actor->active_clip=="run"||actor->active_clip=="walk"||
               (track.retail_pacing&&track.talk_phase==cutscene_pacing::TalkPhase::none&&!track.walk_clip.empty()&&  // any CutWalkAnim (limp, fly, runnormal)
                actor->active_clip==track.walk_clip&&track.walk_clip!=track.idle_clip)){
                actor->active_clip=actor->clips.contains(track.idle_clip)?track.idle_clip:"breathe";actor->animation_time=0;
            }
    }
    if(FinishJumpCameraTour(scene))
        HPVR_LOGI("[hpvr.quest.jump_lesson] status=CAMERA_TAIL_SKIPPED cue=CutEnd dialogue=FINISHED");
    if(state.map_id==kHogwartsReturnMapId&&state.frontend.vr.first_person_cutscenes&&ReleaseReturnCameraTail(scene))
        HPVR_LOGI("[hpvr.quest.cutscene] status=CAMERA_TAIL_RELEASED object=cutscene4");
    if(ReleaseCutsceneControlIfReady(scene)){
        HPVR_LOGI("[hpvr.quest.cutscene] status=CONTROL_RELEASED object=%s background_tracks=CONTINUE",scene.object_name.c_str());
    }
    // If Ron is the last completed track, extend it before the all-finished
    // check closes the scene. The lead is independent of Harry's approach.
    for(auto& track:scene.tracks)if(track.finished&&track.actor_reference==1348&&scene.object_name=="cutscene51"&&!scene.cues.contains("ron_lead_started")){
        auto lead=state.ron_lead;ResumeRonLead(lead,state.character_draws);
        track=lead.tracks.front();scene.cues.insert("ron_lead_started");all_finished=false;
        for(const auto& loc:lead.locations)if(std::ranges::none_of(scene.locations,[&](const auto& old){return AsciiFold(old.alias)==AsciiFold(loc.alias);}))scene.locations.push_back(loc);
    }
    if (all_finished || std::ranges::all_of(
            scene.tracks, [](const auto& track) { return track.finished; })) {
        scene.playing = false;
        state.cutscene_view.held=scene.camera_active&&scene.camera_position_valid;  // no Release line: the next scene keeps the camera
        state.cutscene_view.held_position=scene.camera_position;state.cutscene_view.idle=0;
        scene.camera_active = false;
        HPVR_LOGI(
            "[hpvr.quest.cutscene] status=FINISHED object=%s "
            "commands=%zu spoken=%zu cues=%zu",
            scene.object_name.c_str(),scene.executed_commands, scene.spoken_lines, scene.cues.size());
    }
}

void QuestScene::Advance(const float delta_seconds) {
    State& state = *state_;
    const auto near_level=UseCollisionGrid(state);
    if(!state.frontend.WorldVisible())state.house_point_hud.Reset(state.frontend.progress.house_points[campaign::kGryffindor]);
    else state.house_point_hud.Advance(state.frontend.progress.house_points[campaign::kGryffindor],delta_seconds,
        !state.tracking_active||state.frontend.PausesWorld());
    // Tick before map-specific early returns. A VR panel over gameplay is live.
    state.effects_clock.Advance(delta_seconds,
        state.tracking_active && !state.frontend.PausesWorld());
    AdvanceSubtitles(delta_seconds);
    if(!state.tracking_active||!std::isfinite(delta_seconds)||delta_seconds<=0)return;
    // HPConsole.ChangeLevel autosaves on the first tick of a travelled-to map.
    if(state.arrival_save_pending&&!state.restoring){state.arrival_save_pending=false;
        state.frontend.progress.health=campaign_flow::SavedHealth(state.frontend.progress.health);
        if(state.frontend.Save())HPVR_LOGI("[hpvr.quest.travel] status=ARRIVAL_SAVED map=%u slot=%u",state.map_id,state.frontend.slot+1);}
    if(state.frontend.PausesWorld()){
        if(state.map_id==2){state.broom.session.previous_valid=false;broom::ResetFlight(state.broom.motion);}
        auto& front=state.frontend;
        if(front.screen==FrontScreen::Story&&front.story_interlude){TickStoryInterlude(state,delta_seconds);return;}
        if(front.screen==FrontScreen::Story){
            const auto index=5U+front.page;
            if(!front.page_voice_started && front.page_time>=1.9F){
                front.page_voice_started=state.audio.PlayDialogue(index);
            }
            const auto old_page=front.page;
            const auto action=front.TickStory(delta_seconds,1.9F+state.audio.DialogueDurationSeconds(index));
            if(front.page!=old_page)state.audio.StopDialogue();
            if(action==FrontAction::StoryDone)StartOpening();
        }
        if(HasEndingScene(state.map_id))TickEndingFlow(state,delta_seconds);  // credits roll
        return;
    }
    world_fx::Advance(state.world_fx,delta_seconds);  // every map, paused with the world
    TickGameplayVisuals(state);  // last simulated mines, shots, doxies, beans -> world_fx.gameplay
    TickPawnFx(state,delta_seconds);  // pawn trails and halos, runtime meshes
    BlowTorches(state.torch_winds,state.flames,[&](std::int32_t wind){
        return state.dungeon.active?state.dungeon.runtime.WindStrength(wind):state.dungeonb.loaded()?state.dungeonb.WindLevel(wind):0.0F;});
    AdvanceWarnTriggers();AdvanceLevelHud(delta_seconds);
    if(IsRemChaseMap(state.map_id)){AdvanceRemChase(delta_seconds);FlushFlightAudio(delta_seconds);return;}
    if(IsWalkingSpellMap(state.map_id)&&!HasCharmsScene(state.map_id)){AdvanceChallenge(delta_seconds);return;}
    if(HasCharmsScene(state.map_id)){AdvanceCharms(delta_seconds);return;}
    if(IsBroomMap(state.map_id)){AdvanceBroom(delta_seconds);FlushFlightAudio(delta_seconds);return;}
#if HPVR_ENABLE_QUIDDITCH_RUNTIME
    if(HasQuidditchMatch(state.map_id)){AdvanceQuidditch(delta_seconds);FlushFlightAudio(delta_seconds);return;}
#endif
    if(IsFlyKeysMap(state.map_id)){AdvanceFlyKeys(delta_seconds);FlushFlightAudio(delta_seconds);return;}
    state.spell_targets.Advance(delta_seconds);
    if (std::isfinite(delta_seconds) && delta_seconds > 0.0F) {
        const float step = std::min(delta_seconds, 0.05F);
        for(auto& knight:state.knights){
            knight.time=std::fmod(knight.time+step,380.0F/30);
            const int phase=knight.time<.667F?0:knight.time<2.667F?1:knight.time<3.334F?2:
                knight.time<6.334F?3:knight.time<7.001F?4:knight.time<9.001F?5:knight.time<9.668F?6:7;
            if(phase!=knight.last_sound_phase&&(phase%2)==0){
                const auto d=SubtractVector(state.last_player,knight.origin);
                const float distance=std::sqrt(DotVector(d,d));
                // Knight PlaySound(armor_head_move*): the knight's SLOT_Misc (anonymous on chapter-one rows)
                if(distance<5)(void)state.audio.PlayWorldEffectFrom(39U+unsigned(phase/2)%2,.55F*(1-distance/5),
                    effect_mix::LegacyEffectSource(state.map_id,knight.actor,effect_mix::Slot::misc));
            }
            knight.last_sound_phase=phase;
        }
        PlayFrogCroaks(state.bean_time,state.bean_time+step);
        state.bean_time=std::fmod(state.bean_time+step,1000.0F);
        state.card_pickup.Advance(step);
        for(auto& flight:state.pickup_flights)flight.elapsed+=step;
        std::erase_if(state.pickup_flights,[](const auto& flight){return flight.elapsed>=flight.duration;});
        state.bean_hud_time=std::max(0.0F,state.bean_hud_time-step);
        state.health_flash_time=std::max(0.0F,state.health_flash_time-step);
        const bool was_cutscene=IsCutscenePlaying();
        if(state.bump_actor&&(!state.audio.DialogueBusy()||state.intro_cutscene.playing)){
            if(!state.intro_cutscene.playing||std::ranges::none_of(state.intro_cutscene.tracks,[&](const auto& t){return t.actor_reference==state.bump_actor;}))
              for(auto& actor:state.character_draws)if(actor.actor_reference==state.bump_actor){
                actor.active_clip="breathe";actor.desired_yaw=state.bump_restore_yaw;
            }
            state.bump_actor=0;
        }
        AdvanceIntroCutscene(step);
        SettleStoppedActors(state.intro_cutscene,state.character_draws);
        // The owned Ghost uses flying Float animation and no world collision.
        // Schedule its classroom pass visibly instead of depending on its
        // original random 120-second patrol arriving during the VR lesson.
        if(state.frontend.progress.quest_stage==19||state.frontend.progress.quest_stage==20){
            if(state.lesson_ghost_time==0){
                auto harry=state.last_player,teacher=state.last_player;
                for(const auto& a:state.character_draws){
                    if(a.actor_reference==kHarryActorReference)harry=AddVector(a.base_origin,a.cutscene_offset);
                    if(a.actor_reference==777)teacher=AddVector(a.base_origin,a.cutscene_offset);
                }
                state.lesson_ghost_center=AddVector(teacher,ScaleVector(SubtractVector(harry,teacher),.35F));
                state.lesson_ghost_center[1]=teacher[1]+1.0F;
                auto direction=SubtractVector(teacher,harry);direction[1]=0;
                if(!NormalizeVector({direction[2],0,-direction[0]},&state.lesson_ghost_direction))state.lesson_ghost_direction={1,0,0};
            }
            state.lesson_ghost_time+=step;
        }
        for(auto& a:state.character_draws)if(a.actor_reference==3148){
            const float t=state.lesson_ghost_time;
            a.enabled=t>1&&t<9&&(state.frontend.progress.quest_stage==19||state.frontend.progress.quest_stage==20);
            if(!a.enabled&&AdvanceAmbientGhost(state.ambient_ghost,a,state.last_player,step))continue;  // auto state patrol
            const auto position=AddVector(state.lesson_ghost_center,ScaleVector(state.lesson_ghost_direction,(t-5)*2));
            a.cutscene_offset=SubtractVector(position,a.base_origin);
            a.yaw=a.desired_yaw=std::atan2(state.lesson_ghost_direction[0],state.lesson_ghost_direction[2]);
        }
        AdvanceChildren(state.children, state.doors, state.collision_triangles, step);
        AdvanceTutorialDoors(state.tutorial_doors,state.doors,state.beans,state.frontend.progress,state.last_player,state.character_draws,state.children);
        AdvanceMapZeroAudio(step);
        for (auto& door : state.doors) {
            door.phase = std::clamp(door.phase + (door.opening ? step : -step) / door.duration, 0.0F, 1.0F);
        }
        for (auto& actor : state.character_draws) {
            actor.animation_time += step;
            const float angle = std::remainder(actor.desired_yaw - actor.yaw, kTau);
            actor.yaw += std::clamp(angle, -step * 8.0F, step * 8.0F);
        }
        if(was_cutscene&&!IsCutscenePlaying()){
            state.frontend.progress.quest_stage=state.intro_cutscene.object_name=="cutscene4"?1U:
                state.intro_cutscene.object_name=="cutscene51"?3U:
                state.intro_cutscene.object_name=="cutscene52"?6U:
                state.intro_cutscene.object_name=="cutscene54"?10U:
                state.intro_cutscene.object_name=="cutscene5"?10U:
                state.intro_cutscene.object_name=="cutscene55"?12U:
                state.intro_cutscene.object_name=="cutscene56"?14U:
                state.intro_cutscene.object_name=="cutscene1"?16U:
                state.intro_cutscene.object_name=="cutscene58"?18U:
                state.intro_cutscene.object_name=="cutscene3"?12U:
                state.intro_cutscene.object_name=="cutscene60"?23U:20U;
            if(state.intro_cutscene.object_name=="cutscene5"){
                state.frontend.progress.peeves_phase=3;MoveTwinsToNextRoom(true);
            }
            if(state.intro_cutscene.object_name=="cutscene56"){
                auto& progress=state.frontend.progress;progress.filch_seen=true;
                progress.quest_stage=std::max(16U,progress.filch_resume_stage);progress.filch_resume_stage=0;
            }
            for(auto& actor:state.character_draws){
                if(actor.actor_reference==1329||actor.actor_reference==1326)actor.enabled=true;
                if(actor.actor_reference==1510||actor.actor_reference==1627||actor.actor_reference==1538||
                   actor.actor_reference==1618||actor.actor_reference==1296||actor.actor_reference==777)actor.enabled=true;
                if(actor.actor_reference==1396||actor.actor_reference==1390)actor.enabled=false;
            }
            for(const auto& actor:state.character_draws)if(actor.actor_reference==kHarryActorReference){
                state.last_player=AddVector(actor.base_origin,actor.cutscene_offset);
                state.last_player[1]+=kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters;
            }
            if(state.frontend.progress.quest_stage==1){
                PlaceWaitingTwins(state.twins_intro,state.character_draws,state.collision_triangles);
            }
            state.frontend.paused=FrontScreen::Game;
            if(state.exit_return.valid){
                state.last_player=AddVector(state.last_player,state.exit_return.offset);
                state.last_yaw=state.exit_return.yaw;
            }
            state.exit_return.valid=false;
            SaveCheckpoint();state.placement=state.frontend.progress;state.restore_pending=true;
            state.save_clock=0;  // the authored MusicEvents keep the song
            if(state.frontend.progress.quest_stage==23){
                RequestLevelTravel({});
            }
        } else if(!IsCutscenePlaying()){
            auto& stage=state.frontend.progress.quest_stage;
            if(stage==1){
                const auto d=SubtractVector(state.last_player,state.ron_intro.trigger_position);
                if(std::hypot(d[0],d[2])<state.ron_intro.trigger_radius &&
                   std::abs(d[1]-kPlayerEyeHeightMeters)<2.0F)StartRonEncounter();
            } else if(stage==3){
                for(const auto& loc:state.ron_intro.locations)if(AsciiFold(loc.alias)=="ronwait"){
                    const auto d=SubtractVector(state.last_player,loc.position);
                    if(std::hypot(d[0],d[2])<2.0F && std::abs(d[1])<2.5F){
                        stage=4;SaveCheckpoint();
                        HPVR_LOGI("[hpvr.quest.first] status=RON_REACHED next=TWINS");
                    }
                }
            }
            if(stage==3||stage==4){
                if(!state.intro_cutscene.playing&&!RonAtTwins(state.ron_lead,state.character_draws)){
                    state.intro_cutscene=state.ron_lead;
                    ResumeRonLead(state.intro_cutscene,state.character_draws);
                    HPVR_LOGI("[hpvr.quest.ron] status=LEADING source=CutScene0 camera=UNCHANGED");
                }
                AdvanceTwinsPlot(state);
                const auto d=SubtractVector(state.last_player,state.twins_intro.trigger_position);
                if(RonAtTwins(state.ron_lead,state.character_draws)&&
                   std::hypot(d[0],d[2])<state.twins_intro.trigger_radius&&std::abs(d[1]-kPlayerEyeHeightMeters)<2)
                    StartTwinsEncounter();
            }
            if(stage>=6&&!state.climb.active){
                auto& collected=state.frontend.progress.collected_beans;
                for(const auto& bean:state.beans){
                    if(bean.kind==1&&state.frontend.progress.frog_taken)continue;
                    if(bean.kind==2&&(!state.frontend.progress.card_awarded||state.frontend.progress.card_taken))continue;
                    if(std::ranges::binary_search(collected,bean.actor_reference))continue;
                    auto body=state.last_player;body[1]-=kPlayerEyeHeightMeters;
                    // Vertical gating prevents collecting a bean through its shelf.
                    if(!CanCollectBean(state.collision_triangles,body,bean.position))continue;
                    if(bean.kind){
                        if(bean.kind==1){state.frontend.progress.frog_taken=true;state.frontend.progress.health=std::min(100U,state.frontend.progress.health+20);
                            (void)state.audio.PlayWorldEffect(state.frog_sound,.8F);
                        }else{
                            state.frontend.progress.card_taken=true;
                            state.frontend.progress.earned_cards|=campaign::CardMask(101);
                            state.card_pickup={bean.actor_reference,0,
                                std::clamp(state.audio.DialogueDurationSeconds(state.card_sound),.5F,8.0F),
                                state.bean_time*1.8F+bean.actor_reference};
                            (void)state.audio.PlayWorldEffect(state.card_sound,.9F);
                            HPVR_LOGI("[hpvr.quest.reward] status=CARD_COLLECTED sound=pickup_wizardcard2");
                        }
                        SaveCheckpoint();continue;
                    }
                    StartPickupFlight(bean.actor_reference);
                    collected.insert(std::lower_bound(collected.begin(),collected.end(),bean.actor_reference),bean.actor_reference);
                    state.bean_hud_time=4.0F;
                    state.audio.PlayBeanPickup();
                    if(stage==6)stage=7;
                    SaveCheckpoint();
                    HPVR_LOGI("[hpvr.quest.beans] status=COLLECTED actor_ref=%d count=%zu",bean.actor_reference,collected.size());
                }
            }
            if(stage==6||stage==7){
                const auto transfer=SubtractVector(state.last_player,state.twins_transfer.trigger_position);
                const auto next=SubtractVector(state.last_player,state.next_room.trigger_position);
                if(!state.frontend.progress.twins_departed&&!state.intro_cutscene.playing&&
                   ((std::hypot(transfer[0],transfer[2])<state.twins_transfer.trigger_radius&&std::abs(transfer[1]-kPlayerEyeHeightMeters)<2)||
                    (std::hypot(next[0],next[2])<state.next_room.trigger_radius+4&&std::abs(next[1]-kPlayerEyeHeightMeters)<2))){
                    StartTwinsTransition(false);
                }
                const auto d=SubtractVector(state.last_player,state.next_room.trigger_position);
                if(stage==7&&state.frontend.progress.twins_departed&&!state.intro_cutscene.playing&&std::hypot(d[0],d[2])<state.next_room.trigger_radius&&std::abs(d[1]-kPlayerEyeHeightMeters)<2){
                    stage=8;SaveCheckpoint();HPVR_LOGI("[hpvr.quest.climb] status=LESSON_COMPLETE");
                }
            }
            if(stage==8){
                const auto d=SubtractVector(state.last_player,state.next_room.trigger_position);
                if(std::hypot(d[0],d[2])<state.next_room.trigger_radius&&std::abs(d[1]-kPlayerEyeHeightMeters)<2)
                    StartJumpLesson(false);
            }
            // hpvr/quest_tut1_peeves.h: Peeves before and after the ambush
            const auto PoseTut1Peeves=[](CharacterDraw& ghost,std::string_view clip){
                const std::string name=clip=="float"||!ghost.clips.contains(std::string(clip))?"run":std::string(clip);
                if(ghost.active_clip!=name){ghost.active_clip=name;ghost.animation_time=0;}
                ghost.animation_loop=name!="seeharry";
            };
            const auto AdvanceTut1Peeves=[&](float seconds,bool before){
                float see_harry=1.6F;
                for(const auto& a:state.character_draws)if(a.actor_reference==2968)if(const auto c=a.clips.find("seeharry");c!=a.clips.end())see_harry=c->second.duration;
                const auto step_result=before?tut1_peeves::AdvanceBefore(state.tut1_peeves,state.tut1_peeves_route,state.last_player,seconds):
                    tut1_peeves::AdvanceAfter(state.tut1_peeves,state.tut1_peeves_route,state.last_player,seconds,see_harry,!state.audio.DialogueBusy());
                state.tut1_peeves_trail=step_result.trail;
                // PlaySound(snd, SLOT_Talk, , , 1000.0): heard within 1000 uu
                const auto d=SubtractVector(state.last_player,state.tut1_peeves.position);
                if(step_result.voice&&!state.audio.DialogueBusy()&&DotVector(d,d)<20*20)
                    if(const auto clip=GameplayDialogueIndex(state.frontend.assets,step_result.voice))(void)state.audio.PlayDialogue(*clip);
                return step_result;
            };
            if(stage==10){
                auto& phase=state.frontend.progress.peeves_phase;
                const auto trigger=SubtractVector(state.last_player,state.peeves_trigger);
                for(auto& ghost:state.character_draws)if(ghost.actor_reference==2968){
                    ghost.enabled=phase==1;
                    auto position=state.peeves_home;
                    if(phase==0){  // Trigger24 -> patrol -> waitforTrigger2 at baseStation1
                        const auto before=AdvanceTut1Peeves(step,true);
                        ghost.enabled=before.visible;
                        if(before.visible)position=state.tut1_peeves.position;
                        PoseTut1Peeves(ghost,before.clip);
                        if(std::hypot(trigger[0],trigger[2])<4.6F&&std::abs(trigger[1]-kPlayerEyeHeightMeters)<3){
                            phase=1;state.peeves_time=0;state.peeves_hit=false;state.peeves_from=position;ghost.enabled=true;state.tut1_peeves_trail=false;
                            state.peeves_to=state.last_player;state.peeves_to[1]-=1.4F;
                            if(auto clip=GameplayDialogueIndex(state.frontend.assets,"111Peeves1"))(void)state.audio.PlayDialogue(*clip);
                            SaveCheckpoint();HPVR_LOGI("[hpvr.quest.peeves] status=FLY_AT_PLAYER camera=UNCHANGED");
                        }
                    }
                    if(phase==1){
                        state.peeves_time+=step;
                        float duration=3;
                        if(auto clip=GameplayDialogueIndex(state.frontend.assets,"111Peeves1"))duration=std::max(duration,state.audio.DialogueDurationSeconds(*clip));
                        const float t=state.peeves_time;
                        const float blend=std::clamp(t/.9F,0.0F,1.0F);
                        if(t<.9F){state.peeves_to=state.last_player;state.peeves_to[1]-=1.0F;}
                        position=AddVector(state.peeves_from,ScaleVector(SubtractVector(state.peeves_to,state.peeves_from),blend));
                        if(t>=.9F&&!state.peeves_hit){
                            state.peeves_hit=true;
                            const auto before=state.frontend.progress.health;
                            if(ApplyFirstPeevesContact(state.frontend.progress))state.health_flash_time=3;
                            state.damage_cooldown=1;
                            SaveCheckpoint();HPVR_LOGI("[hpvr.quest.peeves] status=CONTACT_DAMAGE raw=5 max_raw=50 before=%u after=%u camera=UNCHANGED",before,state.frontend.progress.health);
                        }
                        if(t>duration)position=AddVector(state.peeves_to,ScaleVector(SubtractVector(state.peeves_retreat,state.peeves_to),std::clamp(t-duration,0.0F,1.0F)));
                        const std::string clip=t<.9F||t>duration?"run":"grab";
                        if(ghost.active_clip!=clip){ghost.active_clip=clip;ghost.animation_time=0;}
                        if(t>duration+1.0F)StartTwinsTransition(true);
                    }
                    ghost.cutscene_offset=SubtractVector(position,ghost.base_origin);
                    const auto facing=SubtractVector(state.last_player,position);ghost.desired_yaw=std::atan2(facing[0],facing[2]);
                    if(phase>=2){ghost.enabled=true;ghost.cutscene_offset=SubtractVector(state.peeves_retreat,ghost.base_origin);}
                }
                const auto d=SubtractVector(state.last_player,state.jump_finish.trigger_position);
                if(phase==3&&std::hypot(d[0],d[2])<state.jump_finish.trigger_radius&&std::abs(d[1]-kPlayerEyeHeightMeters)<2)
                    StartJumpLesson(true);
            }
            state.damage_cooldown=std::max(0.0F,state.damage_cooldown-step);
            if(stage>=10&&state.frontend.progress.peeves_phase>=2){
                state.peeves_time+=step;
                for(auto& ghost:state.character_draws)if(ghost.actor_reference==2968){
                    // State taunt at basestation2, Trigger26 -> obspatrol
                    if(state.tut1_peeves.phase<tut1_peeves::Phase::to_taunt)state.tut1_peeves.position=state.peeves_retreat;
                    const auto after=AdvanceTut1Peeves(step,false);
                    const auto p=state.tut1_peeves.position;
                    ghost.enabled=stage<=12;PoseTut1Peeves(ghost,after.clip);ghost.cutscene_offset=SubtractVector(p,ghost.base_origin);
                    const auto d=SubtractVector(state.last_player,AddVector(p,{0,1.0F,0}));
                    ghost.desired_yaw=std::atan2(d[0],d[2]);
                    if(ghost.enabled&&DotVector(d,d)<1.2F*1.2F&&state.damage_cooldown==0){
                        ApplyTutorialDamage(state.frontend.progress);state.health_flash_time=2;state.damage_cooldown=1;SaveCheckpoint();
                    }
                }
            }
            if(!state.intro_cutscene.playing){
                if(TutorialRewardReady(state.frontend.progress)){
                    for(const auto& fred:state.character_draws)if(fred.actor_reference==1329&&fred.enabled){
                        const auto target=AddVector(AddVector(fred.base_origin,fred.cutscene_offset),{0,1.2F,0});
                        const auto delta=SubtractVector(target,state.last_player);
                        const float distance=std::sqrt(DotVector(delta,delta));
                        const bool visible=distance<.01F||BasicRayDistance(state.collision_triangles,state.last_player,ScaleVector(delta,1/distance))>=distance-.1F;
                        if(state.reward_approach.Update(state.frontend.progress,distance,visible))StartTutorialScene(true);
                    }
                }else if((stage!=12||state.frontend.progress.card_awarded)){
                    if(const auto encounter=SelectStoryEncounter(stage,state.story_encounters,state.last_player,state.frontend.progress.filch_seen))
                        StartStoryEncounter(*encounter);
                }
            }
            if(stage==20){
                state.lesson_wait=std::max(0.0F,state.lesson_wait-step);
                if(!state.lesson_intro_started&&!state.audio.DialogueBusy()){
                    state.lesson_intro_started=true;
                    if(auto i=GameplayDialogueIndex(state.frontend.assets,"quirrell_lesson_99")){
                        (void)state.audio.PlayDialogue(*i);state.lesson_wait=state.audio.DialogueDurationSeconds(*i);
                    }
                }
                if((state.frontend.progress.lesson_passes==4||state.lesson_finish_pending)&&state.lesson_wait==0&&!state.audio.DialogueBusy())StartTutorialScene(false);
            }
            state.bump_cooldown=std::max(0.0F,state.bump_cooldown-step);
            for(auto& [id,bump]:state.bump_states)bump.cooldown=std::max(0.0F,bump.cooldown-step);
            // Leaving while the previous line is still playing also rearms it.
            for(const auto& actor:state.character_draws){
                const auto id=BumpProfileActor(actor.actor_reference,stage,state.bean_twins_staged);
                if(auto bump=state.bump_states.find(id);bump!=state.bump_states.end()){
                    auto chest=AddVector(actor.base_origin,actor.cutscene_offset);chest[1]+=1.2F;
                    const auto d=SubtractVector(chest,state.last_player);
                    if(DotVector(d,d)>2.3F*2.3F)bump->second.near=false;
                }
            }
            if(!state.intro_cutscene.playing&&!state.audio.DialogueBusy()){
                for(auto& actor:state.character_draws){
                    if(!actor.enabled||actor.child_template||actor.actor_reference==kHarryActorReference)continue;
                    if((actor.actor_reference==1329||actor.actor_reference==1326)&&
                       (state.frontend.progress.card_awarded||(stage>=12&&state.frontend.progress.collected_beans.size()>=25)))continue;
                    const auto id=BumpProfileActor(actor.actor_reference,stage,state.bean_twins_staged);
                    const auto profile=std::ranges::find_if(state.frontend.assets.bump_speech,[&](const auto& p){return p.actor_reference==id;});
                    if(profile==state.frontend.assets.bump_speech.end())continue;
                    auto& bump=state.bump_states[id];auto chest=AddVector(actor.base_origin,actor.cutscene_offset);chest[1]+=1.2F;
                    const auto delta=SubtractVector(chest,state.last_player);const float distance=std::sqrt(DotVector(delta,delta));
                    if(distance>2.3F)bump.near=false;
                    if(distance>1.9F||distance<.01F||bump.near||bump.cooldown>0||state.bump_cooldown>0)continue;
                    if(BasicRayDistance(state.collision_triangles,state.last_player,ScaleVector(delta,1/distance))<distance-.1F)continue;
                    const auto index=GameplayDialogueIndex(state.frontend.assets,profile->lines[bump.next%profile->lines.size()]);
                    if(!index||!state.audio.PlayDialogue(*index))continue;
                    bump.near=true;bump.cooldown=0;++bump.next;state.bump_cooldown=.25F;
                    state.bump_actor=actor.actor_reference;state.bump_restore_yaw=actor.desired_yaw;
                    actor.desired_yaw=std::atan2(-delta[0],-delta[2]);
                    actor.active_clip=actor.clips.contains("talk2")?"talk2":actor.clips.contains("talk1")?"talk1":"breathe";
                    actor.animation_time=0;
                    HPVR_LOGI("[hpvr.quest.bump] status=SPEAK actor=%d source=%d clip=%zu camera=UNCHANGED",actor.actor_reference,id,*index);
                    break;
                }
            }
            state.save_clock+=step;
            if(state.save_clock>=15.0F){SaveCheckpoint();state.save_clock=0;}
        }
        if (state.projectile.flying) {
            state.projectile.distance_m = std::min(
                state.projectile.terminal_distance_m,
                state.projectile.distance_m +
                    step * SpellSpeedMetersPerSecond(state.projectile.spell));
            if (state.projectile.distance_m >=
                state.projectile.terminal_distance_m) {
                state.projectile.flying = false;
                state.projectile.impacting = true;
                state.projectile.impact_seconds = 0.0F;
                state.projectile.impact_position = AddVector(
                    state.projectile.origin,
                    ScaleVector(state.projectile.direction,
                                state.projectile.terminal_distance_m));
                if (state.projectile.target.hit &&
                    state.spell_targets.ApplyHit(
                        state.projectile.target,
                        state.projectile.direction)) {
                    state.projectile.hit_effects = true;
                    state.audio.PlaySpellHit();
                    HPVR_LOGI(
                        "[hpvr.quest.spell.projectile] status=IMPACT "
                        "serial=%llu actor_ref=%d distance_m=%.3f",
                        static_cast<unsigned long long>(
                            state.projectile.target.serial),
                        state.projectile.target.actor_reference,
                        state.projectile.terminal_distance_m);
                } else {
                    HPVR_LOGI(
                        "[hpvr.quest.spell.projectile] status=MISS_END "
                        "serial=%llu distance_m=%.3f",
                        static_cast<unsigned long long>(
                            state.projectile.target.serial),
                        state.projectile.terminal_distance_m);
                }
            }
        } else if (state.projectile.impacting) {
            state.projectile.impact_seconds += step;
            if (state.projectile.impact_seconds >= kFlipendoImpactSeconds) {
                state.projectile.impacting = false;
            }
        }
    }
    if (!std::isfinite(delta_seconds) || delta_seconds <= 0.0F ||
        state.animation_frame_count == 0) {
        return;
    }
    const float loop_seconds =
        static_cast<float>(state.animation_frame_count) /
        kCharacterAnimationFramesPerSecond;
    state.animation_elapsed_seconds = std::fmod(
        state.animation_elapsed_seconds + std::min(delta_seconds, 0.05F),
        loop_seconds);
    state.current_animation_frame =
        static_cast<std::uint32_t>(
            state.animation_elapsed_seconds *
            kCharacterAnimationFramesPerSecond) %
        state.animation_frame_count;
}

// Whatever moved Harry since the last frame (walk, jump, slide, push-out, and the head
// itself: the capsule follows the tracked head, which no resolver sees), his capsule centre never passes through a
// wall (quest_wall_crossing.inl). The segment starts at the centre this guard last accepted, so a head drift
// that put the centre just behind a face is caught too. Mantles go over the lip and are left alone; a jump of more
// than half a metre between frames (teleport, restore, cutscene seat) starts a new segment, not guarded on its first frame.
bool QuestScene::ResolvePlayerMovement(
    const std::array<float, 3>& capsule_center,
    const std::array<float, 3>& requested_displacement,
    LocomotionMove* const output) const {
    State& state = *state_;
    const auto near_level=UseCollisionGrid(state);
    const bool climbing=state.climb.active;
    const bool ok=ResolvePlayerMovementUnguarded(capsule_center,requested_displacement,output);
    if(ok&&output&&IsWalkingSpellMap(state.map_id)&&!climbing&&!state.climb.active&&!state.restore_pending&&state.death_time<0){
        if(const auto* from=WallGuardStart(state.wall_guard_valid,state.wall_guard_centre,capsule_center))
            (void)GuardWallCrossing(state.collision_triangles,*from,capsule_center,*output,state.jump.active);
        state.wall_guard_centre=AddVector(capsule_center,output->displacement);state.wall_guard_valid=true;
    }else state.wall_guard_valid=false;
    return ok;
}

bool QuestScene::ResolvePlayerMovementUnguarded(
    const std::array<float, 3>& capsule_center,
    const std::array<float, 3>& requested_displacement,
    LocomotionMove* const output) const {
    State& state = *state_;
    if(state.death_time>=0){*output={};return true;}
    if(state.map_id==2)return ResolveBroomMovement(capsule_center,output);
    if(IsRemChaseMap(state.map_id))return ResolveRemChaseMovement(capsule_center,output);
    if(IsFlyKeysMap(state.map_id))return ResolveFlyKeysMovement(capsule_center,output);
    // Chase locomotion, vaults, BlockAll/BlockPlayer fences.
    if(HasTrollChapter(state.map_id)&&!state.troll.resolving){
        auto request=requested_displacement;
        if(ResolveTrollChaseMovement(capsule_center,request,output))return true;
        if(request!=requested_displacement){
            state.troll.resolving=true;const bool ok=ResolvePlayerMovementUnguarded(capsule_center,request,output);state.troll.resolving=false;return ok;
        }
    }
#if HPVR_ENABLE_QUIDDITCH_RUNTIME
    if(HasQuidditchMatch(state.map_id))return ResolveQuidditchMovement(capsule_center,output);
#endif
    if(HasWalkingSpellLesson(state.map_id)&&state.charms.active_lesson>=0){*output={};return true;}
    if(state.sneak_frozen){*output={};return true;}  // caught: harryfrozen
    if(HasFluffyBoss(state.map_id)&&state.fluffy_control.locomotion_locked){*output={};return true;} // FlutePlay ignores ProcessMove
    if(ChessLocksPlayer()){*output={};return true;}  // the board moves Harry
    if(HasEndingScene(state.map_id)){*output={};return true;}  // Snapes_Office: Harry0 stays parked off stage
    // BlockAll/BlockPlayer: slide the request along the volumes, run the
    // ordinary solver, then shorten whatever it added. A mantle keeps its checked path.
    if(!state.block_volumes.empty()&&!state.block_volumes_resolving){
        PoseBlockVolumes(state.block_volumes,state.doors);
        auto request=requested_displacement;const bool climbing=state.climb.active;
        if(!climbing)(void)block_volumes::Slide(state.block_volumes,kHarryBlockBody,capsule_center,request);
        state.block_volumes_resolving=true;const bool ok=ResolvePlayerMovementUnguarded(capsule_center,request,output);state.block_volumes_resolving=false;
        if(ok&&!climbing&&!state.climb.active&&block_volumes::Limit(state.block_volumes,kHarryBlockBody,capsule_center,output->displacement))++output->blocked_substeps;
        return ok;
    }
    const float rim_pushed=std::exchange(state.rim_push,0.F);  // any step that is not a held push starts it over
    const float climb_distance=std::hypot(requested_displacement[0],requested_displacement[2])*0.65F;
    const auto mountable=[&]()->const std::vector<CollisionTriangle>&{return NearMountWalls(state.mount_walls,state.doors,capsule_center);};
    const float mantle_step=std::clamp(state.physics_step,0.0F,.05F)*1.6F;
    if(state.jump_pending){state.jump_pending=false;
        if(StartJump(state.collision_triangles,capsule_center,state.jump,state.support_velocity))
            HPVR_LOGI("[hpvr.quest.jump] status=%s button=A base_mps=%.2f,%.2f,%.2f",state.jump.velocity>0?"STARTED":"HOVER_DROP",
                state.support_velocity[0],state.support_velocity[1],state.support_velocity[2]);
        else{float floor=0;const float feet=capsule_center[1]-kPlayerCapsuleHalfHeightMeters;
            const bool found=FindCollisionGroundHeight(state.collision_triangles,capsule_center[0],capsule_center[2],feet,&floor);
            HPVR_LOGI("[hpvr.quest.jump] status=REFUSED center=%.3f,%.3f,%.3f in_air=%d floor=%d gap_m=%.3f base_mps=%.2f",capsule_center[0],capsule_center[1],
                capsule_center[2],state.jump.active?1:0,found?1:0,found?feet-floor:0.F,state.support_velocity[1]);}}
    if(IsWalkingSpellMap(state.map_id)&&!state.jump.active&&!state.climb.active){
        const auto next=AddVector(capsule_center,{requested_displacement[0],0,requested_displacement[2]});float ground=0;
        if(!FindCollisionGroundHeight(state.collision_triangles,next[0],next[2],capsule_center[1]-kPlayerCapsuleHalfHeightMeters,&ground)&&
            ClearCapsuleSegment(state.collision_triangles,capsule_center,next)){
            // The fall starts at this edge, not at the last checkpoint (see WalkOffFall).
            state.jump=WalkOffFall(capsule_center);*output={};output->displacement=SubtractVector(next,capsule_center);return true;
        }
    }
    if(state.jump.active){
        if(state.jump.wedged_for>kJumpWedgeReturnSeconds){  // see kJumpWedgeReturnSeconds
            // Only to a spot Harry can stand on; otherwise the full checkpoint restore, which also resets the world.
            auto spot=state.jump.safe_origin;
            if(IsWalkingSpellMap(state.map_id)&&!WedgeReturnSpot(state.collision_triangles,state.challenge.collision_base,state.jump.safe_origin,&spot)){
                HPVR_LOGI("[hpvr.quest.jump] status=WEDGE_NO_FOOTING at=%.2f,%.2f,%.2f",state.jump.safe_origin[0],state.jump.safe_origin[1],state.jump.safe_origin[2]);
                state.jump={};BeginChallengeDeath("WEDGE_NO_FOOTING");*output={};return true;
            }
            HPVR_LOGI("[hpvr.quest.jump] status=WEDGE_RETURN from=%.2f,%.2f,%.2f to=%.2f,%.2f,%.2f",capsule_center[0],capsule_center[1],capsule_center[2],
                spot[0],spot[1],spot[2]);
            state.placement=state.frontend.progress;state.placement.player=spot;
            state.placement.player[1]+=kPlayerEyeHeightMeters;state.placement.yaw=state.last_yaw;
            state.restore_pending=true;state.jump={};*output={};return true;
        }
        if(state.jump.elapsed>6.0F){
            if(IsWalkingSpellMap(state.map_id)){BeginChallengeDeath("FALL_WATCHDOG");*output={};return true;}
            state.placement=state.frontend.progress;state.placement.player=state.jump.safe_origin;
            state.placement.player[1]+=kPlayerEyeHeightMeters;state.placement.yaw=state.last_yaw;
            state.restore_pending=true;state.jump={};*output={};return true;
        }
        const bool was_wedged=Wedged(state.jump);
        const bool ok=StepJump(state.collision_triangles,state.jump,capsule_center,requested_displacement,state.physics_step,output);
        if(ok&&state.jump.active&&Wedged(state.jump)!=was_wedged)HPVR_LOGI("[hpvr.quest.jump] status=%s center=%.2f,%.2f,%.2f",was_wedged?"UNWEDGED":"WEDGED_LANDED",
            capsule_center[0],capsule_center[1],capsule_center[2]);
        if(ok&&!state.jump.active){const auto at=AddVector(capsule_center,output->displacement);float floor=0;
            const bool ground=FindCollisionGroundHeight(state.collision_triangles,at[0],at[2],at[1]-kPlayerCapsuleHalfHeightMeters,&floor);
            HPVR_LOGI("[hpvr.quest.jump] status=LANDED center=%.2f,%.2f,%.2f floor=%s%.2f",at[0],at[1],at[2],ground?"":"NONE:",floor);}
        if(ok&&state.jump.active&&
           std::hypot(requested_displacement[0],requested_displacement[2])>.0001F&&
           BeginClimb(state.collision_triangles,AddVector(capsule_center,output->displacement),requested_displacement,&state.climb,.04F,&mountable())&&
           ClimbClearOfVolumes(state.block_volumes,state.climb)){
            // Reach the lip before the capsule hits the wall. Waiting for
            // body contact lets a jumping player fall below a reachable edge.
            state.climb.start=state.jump.safe_origin;state.jump={};
            HPVR_LOGI("[hpvr.quest.climb] status=AIRBORNE_LEDGE_GRAB");
        }
        if(ok)ResolveCharacterMovement(state.character_draws,state.spell_targets,capsule_center,output);
        if(ok)ResolvePropBlockers(state.prop_blockers,capsule_center,output);
        if(ok)for(const auto& door:state.doors)if((door.tag=="fgsec1"||door.tag=="fgsec2")&&door.phase<.98F)
            ResolveMoverContacts(door.tag=="fgsec1"?state.closed_secret_wall:state.closed_reward_wall,capsule_center,*output);
        if(ok)ResolveTutorialDoors(state.tutorial_doors,state.doors,capsule_center,*output);
        return ok;
    }
    if(state.climb.active){
        if(StepClimb(state.collision_triangles,state.climb,capsule_center,mantle_step,output))return true;
        // Quirrell flips blocks under him: he drops, he does not die.
        // the same on every walking map. A moving brush (Lev3_Lumos LoopMover3 rising) interrupts
        // the mantle; retail Harry.Mount -> state Mounting does SetBase(MountBase) and has no death path, so Harry drops
        // where he is. Rewinding only Harry is still avoided.
        if(state.map_id==3||state.finale.active||IsWalkingSpellMap(state.map_id)){
            SceneLoadTrace::Event(state.frontend.saves,state.map_id,"MANTLE_CANCELLED resume=FALL_IN_PLACE");
            HPVR_LOGI("[hpvr.quest.climb] status=MANTLE_CANCELLED resume=FALL_IN_PLACE center=%.2f,%.2f,%.2f",capsule_center[0],capsule_center[1],capsule_center[2]);
            state.climb={};state.jump={true,0,0,capsule_center};*output={};return true;
        }
        state.placement=state.frontend.progress;state.placement.player=state.climb.start;
        state.placement.player[1]+=kPlayerEyeHeightMeters;state.placement.yaw=state.last_yaw;
        state.restore_pending=true;*output={};return true;
    }
    if (!ResolveCollisionMovement(
            state.collision_triangles, capsule_center,
            requested_displacement, output)) {
        return false;
    }
    const auto stage=state.frontend.progress.quest_stage;
    bool against_sliding_block=false;  // see below
    if(IsWalkingSpellMap(state.map_id)&&output->blocked_substeps&&std::hypot(requested_displacement[0],requested_displacement[2])>.0001F){
        for(std::size_t i=0;i<state.doors.size();++i){const auto& d=state.doors[i];
            if(!d.grid)continue;
            const bool sliding=std::hypot(d.grid_target[0]-d.grid_offset[0],d.grid_target[2]-d.grid_offset[2])>.005F;
            std::array<float,3> low{1e9F,1e9F,1e9F},high{-1e9F,-1e9F,-1e9F};
            for(const auto& t:state.challenge.mover_triangles[i])for(const auto& v:t.vertices){const auto q=MoverPoint(d,v);
                for(unsigned axis=0;axis<3;++axis){low[axis]=std::min(low[axis],q[axis]);high[axis]=std::max(high[axis],q[axis]);}}
            const auto next=AddVector(capsule_center,requested_displacement);
            if(next[0]<low[0]-kPlayerCapsuleRadiusMeters-.03F||next[0]>high[0]+kPlayerCapsuleRadiusMeters+.03F||
               next[2]<low[2]-kPlayerCapsuleRadiusMeters-.03F||next[2]>high[2]+kPlayerCapsuleRadiusMeters+.03F||
               next[1]-kPlayerCapsuleHalfHeightMeters>=high[1]-.02F||next[1]+kPlayerCapsuleHalfHeightMeters<low[1])continue;
            // A block still sliding from the last bump (GridMover BumpMove) is followed, not climbed: the walking
            // mantle mounted it from behind as it moved away (Harry walks 200 uu/s, GridMover16 192 uu in 1.5 s), and the
            // retail air momentum then carried him onto its top, ending the push. A block that cannot move that way is still
            // climbed below.
            if(sliding){against_sliding_block=true;continue;}
            const bool stuck=d.grid_physics.StuckAgainst(requested_displacement[0],requested_displacement[2]);
            (void)state.challenge.graph.Spell(d.actor_reference);
            if(stuck)break;  // it cannot go that way: climb it like any ledge
            return true;
        }
    }
    const bool lesson_room=InClimbLesson(state.twins_intro,state.next_room,capsule_center)||
        (stage>=10&&InClimbLesson(state.next_room,state.jump_finish,capsule_center))||
        (stage>=12&&InClimbLesson(state.jump_finish,state.story_encounters[3],capsule_center));
    if((IsWalkingSpellMap(state.map_id)||(stage>=6&&lesson_room))&&output->blocked_substeps&&!against_sliding_block&&
        std::hypot(output->displacement[0],output->displacement[2])<climb_distance*0.25F&&
        BeginClimb(state.collision_triangles,capsule_center,requested_displacement,&state.climb,.34F,&mountable(),true)&&
        ClimbClearOfVolumes(state.block_volumes,state.climb))
        return StepClimb(state.collision_triangles,state.climb,capsule_center,mantle_step,output);
    state.rim_wait=std::max(0.F,state.rim_wait-state.physics_step);
    if(output->blocked_substeps&&std::hypot(output->displacement[0],output->displacement[2])<std::hypot(requested_displacement[0],requested_displacement[2])*.1F)
        state.rim_push=rim_pushed+state.physics_step;
    if(IsWalkingSpellMap(state.map_id)&&!against_sliding_block&&output->blocked_substeps&&state.rim_push>=kRimPushSeconds&&state.rim_wait<=0&&
        (state.rim_wait=kRimRetrySeconds,FallsFromBlockedRim(state.collision_triangles,capsule_center,requested_displacement,*output,state.physics_step))){
        state.rim_wait=state.rim_push=0;
        HPVR_LOGI("[hpvr.quest.jump] status=RIM_FALL center=%.2f,%.2f,%.2f",capsule_center[0],capsule_center[1],capsule_center[2]);
        state.jump=RimFall(capsule_center,requested_displacement,state.physics_step);*output={};return true;
    }
    ResolveCharacterMovement(state.character_draws, state.spell_targets,
                             capsule_center, output);
    ResolvePropBlockers(state.prop_blockers,capsule_center,output); // HF2 bBlockPlayers props (empty elsewhere)
    for(const auto& door:state.doors)if((door.tag=="fgsec1"||door.tag=="fgsec2")&&door.phase<.98F){
        ResolveMoverContacts(door.tag=="fgsec1"?state.closed_secret_wall:state.closed_reward_wall,capsule_center,*output);
    }
    ResolveTutorialDoors(state.tutorial_doors,state.doors,capsule_center,*output);
    const auto final_position = AddVector(capsule_center, output->displacement);
    for (auto& trigger : state.script_triggers) {
        const float dx = final_position[0] - trigger.position[0];
        const float dz = final_position[2] - trigger.position[2];
        const bool inside = dx * dx + dz * dz <=
                                trigger.radius * trigger.radius &&
                            std::abs(final_position[1] - trigger.position[1]) <=
                                trigger.half_height +
                                    kPlayerCapsuleHalfHeightMeters;
        if (inside && !trigger.inside) {
            HPVR_LOGI(
                "[hpvr.quest.script.trigger] status=ENTER actor_ref=%d "
                "object=%s tag=%s event=%s",
                trigger.actor_reference, trigger.object_name.c_str(),
                trigger.tag.c_str(), trigger.event.c_str());
        } else if (!inside && trigger.inside) {
            HPVR_LOGI(
                "[hpvr.quest.script.trigger] status=EXIT actor_ref=%d "
                "object=%s",
                trigger.actor_reference, trigger.object_name.c_str());
        }
        trigger.inside = inside;
    }
    return true;
}

std::int32_t QuestScene::FindChallengeSpellTarget(const std::array<float,3>& origin,
    const std::array<float,3>& direction,float* distance,
    std::array<float,3>* bounds_min,std::array<float,3>* bounds_max,std::optional<float> world_hit) const{
    const auto& state=*state_;
    float nearest=world_hit?*world_hit:block_volumes::RayDistance(state.block_volumes,origin,direction,BasicRayDistance(state.collision_triangles,origin,direction));
    std::int32_t target=0;
    const auto test=[&](std::int32_t reference,const std::array<float,3>& low,const std::array<float,3>& high){
        float a=0,b=nearest+.025F;
        for(unsigned axis=0;axis<3;++axis){
        if(std::abs(direction[axis])<1e-6F){if(origin[axis]<low[axis]||origin[axis]>high[axis])return;}
        else {float l=(low[axis]-origin[axis])/direction[axis],h=(high[axis]-origin[axis])/direction[axis];
            if(l>h)std::swap(l,h);a=std::max(a,l);b=std::min(b,h);}
        }
        if(b>=a&&b>0&&a<=nearest+.025F){
            if(!SpellTargetExposed(state.collision_triangles,state.doors,reference,origin,ScaleVector(AddVector(low,high),.5F)))return;
            nearest=a;target=reference;
            if(bounds_min)*bounds_min=low;if(bounds_max)*bounds_max=high;}
    };
    const bool incendio=IncendioCastable(state.map_id,state.frontend.progress.lesson_best);
    const auto& absorbers=state.challenge.spell_absorbers;  // knights: collision cylinder first-hit, tested first so ties go to the rest
    const auto live_spell=[&](std::int32_t r){const auto* n=state.challenge.graph.Find(r);return n&&n->active&&!n->consumed;};
    // A knight whose cylinder the aim ray meets level with the world hit (a wall touching it) needs the VisibleActors line
    const auto visible=[&](const SpellAbsorber& k){return SpellAbsorberVisible(k,state.player_capsule_valid?state.player_capsule:origin,
        SpellLevelTriangles(state.collision_triangles,state.challenge.collision_base));};
    const auto seen=[&](const SpellAbsorber& k,const std::array<float,3>& low,const std::array<float,3>& high){
        const auto e=SpellRayBoxEntry(origin,direction,low,high,nearest+.025F);
        return e&&(*e<nearest-.05F||visible(k));};
    for(const auto& k:absorbers)if(!SpellAbsorberYieldsToTrigger(k,state.challenge.spatial,live_spell)&&seen(k,k.minimum,k.maximum))test(k.reference,k.minimum,k.maximum);
    for(const auto& zone:state.challenge.spatial)if(zone.spell){
        if(state.map_id==3&&zone.spell_name=="spellaloho"&&!state.frontend.progress.lesson_best[1])continue;
        if(zone.spell_name=="spellincendio"&&!incendio)continue;
        const auto* node=state.challenge.graph.Find(zone.reference);if(!node||!node->active||node->consumed)continue;
        {const float e=SpatialExtentXZ(zone);test(zone.reference,AddVector(zone.position,{-e,-zone.height,-e}),
        AddVector(zone.position,{e,zone.height,e}));}
    }
    for(const auto& prop:state.challenge.props)if(prop.spell_target&&!ChallengeActivated(state.frontend.progress,prop.reference)){
        if(state.map_id==3&&chest::IsChest(prop.name)&&!state.frontend.progress.lesson_best[1])continue;
        test(prop.reference,prop.minimum,prop.maximum);
    }
    if(HasTrollChase(state.map_id))for(const auto& box:TrollSpellBoxes(state.troll))test(box.reference,box.minimum,box.maximum);
    if(HasCharmsScene(state.map_id)&&state.frontend.progress.lesson_best[2])for(const auto& [ref,block]:state.charms.blocks)
        if(!block.plate)test(ref,AddVector(block.minimum,block.offset),AddVector(block.maximum,block.offset));
    for(const auto& a:state.character_draws)if(a.enabled&&!a.player){
        if(state.snare.active&&state.snare.room.Owns(a.actor_reference))continue; // heads below
        const bool lumos_boss=state.lumos_peeves_loaded&&a.actor_reference==state.lumos_peeves.metadata.peeves_actor;
        const bool boss=lumos_boss||(state.map_id==kHogwartsReturnMapId&&a.actor_reference==state.hogwarts_return.metadata.peeves_actor);
        const auto cls=AsciiFold(a.class_name);
        // eVulnerableToSpell 2 actors lock on only once Incendio is castable.
        const bool burnable=incendio&&IsIncendioCharacterTarget(cls,ActorVulnerability(cls,a.vulnerability))&&!a.collision_disabled;
        if(boss){if(!peeves::Vulnerable((lumos_boss?state.lumos_peeves:state.hogwarts_return).battle.motion))continue;}
        else if(state.fire2.loaded&&(cls=="hog2.snail"||Fire2Targetable(state.fire2,a.actor_reference))){}
        else if(!burnable&&(a.flying||(cls!="tut1.tut1gnome"&&cls!="tut1.flipbarrel"&&!((HasGroundsRuntime(state.map_id)||HasGroundsSnails(state.map_id))&&cls=="hog2.snail")&&!(HasStandaloneSnails(state.map_id)&&cls=="hog2.snail")&&
            !(HasCreatureRuntime(state.map_id)&&cls=="hog2.doxie1"&&CreatureSpellTarget(state.creatures,a.actor_reference))&&
            !(HasDirectorCreaturesOnly(state.map_id)&&cls=="hog2.firecrab"&&CreatureSpellTarget(state.creatures,a.actor_reference))&&  // director crab
            !(HasFire1Runtime(state.map_id)&&state.fire1.level.Targetable(a.actor_reference)))))continue;
        // Director creatures: their pose decides (growing snares
        // with bTargetOnlyWhenFullyGrown, wilted tentacula, withered bushes).
        if(HasCreatureRuntime(state.map_id)&&CreatureOwned(state.creatures,a.actor_reference)&&
           !CreatureSpellTarget(state.creatures,a.actor_reference))continue;
        if(cls=="tut1.tut1gnome"&&state.map_id==3&&!state.challenge.gnome_active.contains(a.actor_reference))continue;
        if(cls=="tut1.tut1gnome"&&state.challenge.gnome_hits.contains(a.actor_reference)&&state.challenge.gnome_hits.at(a.actor_reference)>0)continue;
        if(cls=="tut1.flipbarrel"&&state.challenge.barrel_stage>=4)continue;
        const auto center=AddVector(a.collision_center,a.cutscene_offset);
        test(a.actor_reference,{center[0]-a.collision_radius,a.collision_min_y+a.cutscene_offset[1],center[2]-a.collision_radius},
        {center[0]+a.collision_radius,a.collision_max_y+a.cutscene_offset[1],center[2]+a.collision_radius});
        if(target==a.actor_reference&&bounds_min&&bounds_max){
            // Walking capsules are deliberately narrower than rendered models.
            // In particular the barrel must not use the NPC's 0.42m radius cap
            // as its marker plane: that would still bury the effect in its mesh.
            *bounds_min={1e9F,1e9F,1e9F};*bounds_max={-1e9F,-1e9F,-1e9F};
            for(unsigned corner=0;corner<8;++corner){
                std::array<float,3> p{};
                for(unsigned axis=0;axis<3;++axis)p[axis]=(corner&(1U<<axis))?a.visual_maximum[axis]:a.visual_minimum[axis];
                p=AddVector(AddVector(a.base_origin,RotateYaw(SubtractVector(p,a.base_origin),a.yaw-a.base_yaw)),a.cutscene_offset);
                for(unsigned axis=0;axis<3;++axis){(*bounds_min)[axis]=std::min((*bounds_min)[axis],p[axis]);(*bounds_max)[axis]=std::max((*bounds_max)[axis],p[axis]);}
            }
        }
    }
    // FireSeedPlants have no cooked draw (unsampled HPModels anim):
    // target their authored collision cylinder instead.
    if(HasFire1Runtime(state.map_id))for(const auto& plant:state.fire1.level.seeds.plants())
        if(!plant.wilted()&&std::ranges::none_of(state.character_draws,[&](const auto& a){return a.actor_reference==plant.actor&&a.enabled;})){
            const auto c=Fire1ToScene(state.fire1,plant.location);const float r=std::max(.4F,plant.radius*kMetersPerUnrealUnit);
            test(plant.actor,{c[0]-r,c[1]-r,c[2]-r},{c[0]+r,c[1]+r,c[2]+r});
        }
    // DevilsSnareHead (TENT_Bone25) and DevilKidHead targets; the
    // HPBase target trace is 512 uu, 1024 uu once the SnareEncounter started.
    if(state.snare.active&&incendio){
        const auto view=SnareRoomEncounterView(state.snare.frame,state.snare.room);
        for(const auto& t:SnareRoomSceneTargets(state.snare.frame,state.snare.room))if(t.targetable){
            const auto d=SubtractVector(t.position,origin);
            if(std::sqrt(DotVector(d,d))>view.target_range_m+t.radius_m)continue;
            test(t.actor,{t.position[0]-t.radius_m,t.position[1]-t.height_m,t.position[2]-t.radius_m},
                {t.position[0]+t.radius_m,t.position[1]+t.height_m,t.position[2]+t.radius_m});
        }
    }
    // Lev5_Final bottles, mirror and columns at their live positions.
    if(HasFinaleRuntime(state.map_id))for(const auto& t:state.finale.targets){
        std::array<float,3> low{},high{};if(FinaleTargetBounds(state.finale,t,low,high))test(t.reference,low,high);}
    for(std::size_t i=0;i<state.doors.size();++i)if(state.doors[i].grid){
        auto low=std::array<float,3>{1e9F,1e9F,1e9F},high=std::array<float,3>{-1e9F,-1e9F,-1e9F};
        for(const auto& t:state.challenge.mover_triangles[i])for(const auto& v:t.vertices){const auto q=MoverPoint(state.doors[i],v);
        for(unsigned axis=0;axis<3;++axis){low[axis]=std::min(low[axis],q[axis]);high[axis]=std::max(high[axis],q[axis]);}}
        test(state.doors[i].actor_reference,low,high);
    }
    // A reward knight's cylinder when the ray missed its live trigger; then, with no target at all, the
    // drawn knight boxes stand in for baseHarry.ExtendTarget's lock cone.
    for(const auto& k:absorbers)if(SpellAbsorberYieldsToTrigger(k,state.challenge.spatial,live_spell)&&
        !SpellAbsorberOwnsTarget(k,state.challenge.spatial,target)&&seen(k,k.minimum,k.maximum))test(k.reference,k.minimum,k.maximum);
    if(target==0)for(const auto& k:absorbers)if(SpellRayBoxEntry(origin,direction,k.draw_minimum,k.draw_maximum,nearest+.025F)&&visible(k))
        test(k.reference,k.draw_minimum,k.draw_maximum);  // retail ExtendTarget iterates VisibleActors
    *distance=nearest;return target;
}
void QuestScene::LaunchChallengeSpell(const std::array<float,3>& origin,const std::array<float,3>& direction,
    const std::array<float,3>& tip,std::uint64_t serial){
    auto& state=*state_;
    if(!IsWalkingSpellMap(state.map_id)||!CanCast())return;
    float distance=24;
    auto target=FindChallengeSpellTarget(origin,direction,&distance);
    auto destination=AddVector(origin,ScaleVector(direction,distance));
    if(state.wand_lock_valid){
        std::array<float,3> locked_direction{};
        if(NormalizeVector(SubtractVector(state.wand_lock_point,tip),&locked_direction)){
            float locked_distance=24;
            const auto visible=FindChallengeSpellTarget(tip,locked_direction,&locked_distance);
            target=visible==state.wand_lock_actor?visible:0;
            destination=target?state.wand_lock_point:AddVector(tip,ScaleVector(locked_direction,locked_distance));
        }else{  // the tip is on the lock point, inside the target
            target=target==state.wand_lock_actor?target:0;destination=tip;
        }
        state.wand_lock_valid=false;
    }
    if(HasCharmsScene(state.map_id))if(const auto block=state.charms.blocks.find(target);block!=state.charms.blocks.end()){
        state.charms.held_block=target;state.charms.hold_release_armed=state.wand_was_held;
        const auto center=AddVector(ScaleVector(AddVector(block->second.minimum,block->second.maximum),.5F),block->second.offset);
        const auto delta=SubtractVector(center,tip);state.charms.hold_distance=std::clamp(std::sqrt(DotVector(delta,delta)),1.2F,8.0F);
        // Keep the initial grab point: aiming at a low face must not pin the
        // centre into the floor. Start with a small, collision-swept lift.
        state.charms.hold_offset=SubtractVector(AddVector(center,{0,.45F,0}),
            AddVector(state.charms.wand_tip,ScaleVector(state.charms.wand_direction,state.charms.hold_distance)));
        HPVR_LOGI("[hpvr.quest.charms.block] status=GRABBED ref=%d plate=%d distance=%.3f",target,block->second.plate,state.charms.hold_distance);
        if(PresentsSpell(state.gameplay_visuals,GestureSpell::Wingardium))  // SPELLLEV hit: Wing_hit on the block
            state.gameplay_visuals.endings.push_back({gameplay_visuals::Kind::spell_wing,0,center,gameplay_visuals::End::burst});
        state.wand_cast_consumed=true;state.basic_cast.flying=false;state.aim_actor=0;SpeakSpellCast(GestureSpell::Wingardium,serial);return;
    }
    std::array<float,3> flight{};const auto delta=SubtractVector(destination,tip);
    // The wand tip is already inside the target volume (they reach 1.9 m): the spell
    // starts there and touches it at once, as a projectile spawned inside a trigger does in UE1.
    if(!NormalizeVector(delta,&flight)&&!NormalizeVector(direction,&flight))return;
    state.challenge.impact_actor=target;state.challenge.impact_spell=ActiveGestureSpell();state.projectile={};state.projectile.origin=tip;
    state.projectile.direction=flight;state.projectile.target.serial=serial;
    state.projectile.terminal_distance_m=std::max(.02F,std::sqrt(DotVector(delta,delta)));
    state.projectile.spell=ActiveGestureSpell();
    state.projectile.flying=true;state.basic_cast.flying=false;state.wand_cast_consumed=true;
    BeginLumosProjectile(state.lumos,state.projectile.spell==GestureSpell::Lumos,target!=0);  // retail spelllumas flight
    SpeakSpellCast(state.projectile.spell,serial); // baseSpell.PlayIncantateSound
    HPVR_LOGI("[hpvr.quest.challenge.spell] serial=%llu target=%d distance=%.3f",static_cast<unsigned long long>(serial),target,state.projectile.terminal_distance_m);
}
bool QuestScene::DispatchFlipendo(const FlipendoEvent& event) {
    if(!CanCast())return true;
    auto& state=*state_;
    const auto near_level=UseCollisionGrid(state);
    if(HasWalkingSpellLesson(state.map_id)&&state.charms.active_lesson>=0){SubmitCharmsLesson(event.score);return true;}
    if(IsWalkingSpellMap(state.map_id)){
        if(event.spell!=ActiveGestureSpell())return true;
        SpellTargetResult validation{};
        if(!state.spell_targets.Consume(event,&validation))return false;
        std::array<float,3> direction{};if(!NormalizeVector(event.locked_direction,&direction))return false;
        LaunchChallengeSpell(event.locked_origin,direction,event.release_tip,event.serial);
        return true;
    }
    if(state.frontend.progress.quest_stage==20){
        if(state.lesson_wait>0||state.audio.DialogueBusy())return true;
        auto& passes=state.frontend.progress.lesson_passes;
        if(passes>=4)return true;
        ++passes;
        auto& progress=state.frontend.progress;
        (void)campaign::RaiseLessonPoints(progress.lesson_points,progress.house_points,
            campaign::kFlipendoLesson,campaign::LessonPoints(passes),static_cast<std::uint32_t>(event.serial));
        if(std::isfinite(event.score))progress.lesson_best[campaign::kFlipendoLesson]=std::max(
            progress.lesson_best[campaign::kFlipendoLesson],static_cast<unsigned>(std::clamp(event.score*100.0F,0.0F,100.0F)));
        SaveCheckpoint();SpeakSpellCast(GestureSpell::Flipendo,event.serial);
        const std::array<const char*,4> lines{"quirrell_lesson_118","quirrell_lesson_154","quirrell_lesson_171","quirrell_lesson_76"};
        if(auto i=GameplayDialogueIndex(state.frontend.assets,lines[passes-1])){
            (void)state.audio.PlayDialogue(*i);state.lesson_wait=state.audio.DialogueDurationSeconds(*i)+.4F;
        }
        HPVR_LOGI("[hpvr.quest.lesson] status=ROUND_PASSED round=%u total=4 score=%.3f",passes,event.score);
        return true;
    }
    SpellTargetResult result{};
    if (!state_->spell_targets.Consume(event, &result)) {
        HPVR_LOGE(
            "[hpvr.quest.npc.spell] status=EVENT_REJECTED serial=%llu",
            static_cast<unsigned long long>(event.serial));
        return false;
    }
    std::array<float, 3> direction{};
    if (!NormalizeVector(event.locked_direction, &direction)) return false;
    state_->projectile = {};
    state_->projectile.origin = event.locked_origin;
    state_->projectile.direction = direction;
    state_->projectile.target = result;
    state_->projectile.terminal_distance_m =
        result.hit ? result.distance_m : kFlipendoMissDistanceMeters;
    state_->projectile.flying = true;
    SpeakSpellCast(GestureSpell::Flipendo, event.serial);
    if (!result.hit) {
        HPVR_LOGI(
            "[hpvr.quest.spell.projectile] status=LAUNCHED_MISS "
            "serial=%llu targets=%zu distance_m=%.3f score=%.6f",
            static_cast<unsigned long long>(event.serial),
            state_->character_draws.size(),
            state_->projectile.terminal_distance_m, event.score);
        return true;
    }
    const CharacterDraw& target =
        state_->character_draws[result.target_index];
    HPVR_LOGI(
        "[hpvr.quest.spell.projectile] status=LAUNCHED_TARGET "
        "serial=%llu actor_ref=%d "
        "class=%s object=%s staged=%s distance_m=%.3f score=%.6f",
        static_cast<unsigned long long>(event.serial), target.actor_reference,
        target.class_name.c_str(), target.object_name.c_str(),
        target.staged ? "YES" : "NO", result.distance_m, event.score);
    return true;
}

bool QuestScene::IsLoaded() const {
    const State& state = *state_;
    std::uint64_t expected_vertices =
        static_cast<std::uint64_t>(state.map_vertex_count) +
        static_cast<std::uint64_t>(state.fixture_vertex_count);
    for (const auto& door : state.doors) {
        if (door.first_vertex != expected_vertices) return false;
        expected_vertices += door.vertex_count;
    }
    const auto auxiliary_vertices=state.AuxiliaryVertexCount();  // chase meshes after the HUD bake; shared helper
    if(auxiliary_vertices>state.vertices.size()||
       (state.map_id==kHogwartsReturnMapId&&(!state.return_apple.count||
        static_cast<std::uint64_t>(state.return_apple.first)+state.return_apple.count!=state.return_cracker.first||
        !state.return_cracker.count||static_cast<std::uint64_t>(state.return_cracker.first)+state.return_cracker.total!=state.vertices.size()))||
       !ValidateRuntimeVertexLayout(state.character_draws,state.beans,state.mirrors,expected_vertices,
           state.vertices.size()-auxiliary_vertices))return false;
    expected_vertices=state.vertices.size();
    const bool map_specific=state.map_id==kHogwartsFront2MapId?ValidateHogFront2Layout(state.challenge,state.grounds,state.charms,state.doors.size()):
        state.map_id==kHogwartsFront3MapId?ValidateHogFront3Layout(state.challenge,state.grounds,state.doors.size(),state.harry_actor):
        HasGroundsRuntime(state.map_id)?
        (state.challenge.graph.healthy()&&state.challenge.scenes.size()==6&&state.doors.size()==65&&state.grounds.plants.size()==28&&state.grounds.walkers.size()==11&&state.charms.blocks.size()==1):state.map_id==kHogwartsReturnMapId?
        (state.challenge.graph.healthy()&&state.challenge.scenes.size()==16&&state.doors.size()==22&&
         state.hogwarts_return.metadata.peeves_actor&&state.return_duel.actor&&state.return_cracker.clips.size()==4):state.map_id==3?
        ValidateCharmsSceneLayout(state.challenge,state.charms,state.doors.size(),state.fixture_actor_count,state.character_draws):state.map_id==2?
        (state.broom.lesson.valid&&state.challenge.graph.healthy()&&state.challenge.scenes.size()==14&&
         state.fixture_actor_count>0&&state.character_draws.size()==7):state.map_id==1?
        (state.challenge.graph.healthy()&&state.doors.size()==67&&state.challenge.scenes.size()==15&&
         state.fixture_actor_count>0&&state.character_draws.size()>=10):
        IsRemChaseMap(state.map_id)?  // two CutScenes, mounted avatar
        (state.remchase.loaded&&state.broom.lesson.valid&&state.challenge.graph.healthy()&&
         state.challenge.scenes.size()==2&&state.broom_avatar.vertex_count>0&&!state.broom_avatar.vertices.empty()&&
         state.remchase.remembrall_mesh.count>0&&state.remchase.bludger_mesh.count>0):
        IsFlyKeysMap(state.map_id)?  // three CutScenes, Exitdoors + CamMover, mounted avatar
        (state.flykeys.loaded&&state.broom.lesson.valid&&state.challenge.graph.healthy()&&
         state.challenge.scenes.size()==3&&state.doors.size()>=state.flykeys.metadata.exit_doors.size()+1&&
         state.broom_avatar.vertex_count>0&&!state.broom_avatar.vertices.empty()):
#if HPVR_ENABLE_QUIDDITCH_RUNTIME
        // Quidditch rows (13 Lev2_Quid1, 21 Lev3_Quid2) are not walking rows; without
        // this check they fell through to the Lev_Tut1 layout and were always rejected.
        HasQuidditchMatch(state.map_id)?(state.quidditch.match!=nullptr&&state.challenge.graph.healthy()&&
            state.challenge.scenes.size()==quidditch::QuidditchCutsceneCount(state.map_id)):
#endif
        // Rows after Hogwarts Grounds (Inc_A, Inc_B, ...) are checked by their campaign row.
        GenericWalkingRowMap(state.map_id)?GenericWalkingRowLoaded(state.map_id,state.challenge.graph.healthy(),
            state.challenge.scenes.size(),state.creatures.tentacula()):
        (state.fixture_actor_count==78&&state.flames.size()==252/*one per CandleF light, more fixtures*/&&state.glows.size()==21&&
         state.glow_vertices.size()==216&&state.character_draws.size()==22+state.children.prototypes.size()&&
         !state.children.prototypes.empty()&&state.doors.size()==15&&state.initial_intro.tracks.size()==5&&
         state.initial_intro.locations.size()==21&&state.ron_intro.available&&state.ron_intro.trigger_radius>0&&
         state.twins_intro.available&&state.twins_intro.tracks.size()==6);
    return map_specific && !state.vertices.empty() && !state.texture_rgba8.empty() &&
           state.map_vertex_count > 0 &&
           // The Quidditch pitch (map 13) has no light fixtures
           (state.fixture_vertex_count > 0 || HasQuidditchMatch(state.map_id)) &&
           state.fire_texture_layer < state.texture_layers &&
           state.character_frame_vertex_count > 0 &&
           state.animation_frame_count == kCharacterAnimationFrameCount &&
           state.vertices.size() == expected_vertices &&
           !state.collision_triangles.empty() &&
           !state.wand_vertices.empty() &&
           (!state.script_triggers.empty() || IsRemChaseMap(state.map_id) || IsFlyKeysMap(state.map_id) ||
            HasQuidditchMatch(state.map_id) ||  // Lev2_RemChase, Lev5_FlyKeys and Lev3_Quid2 have no Trigger actors
            HasEndingScene(state.map_id)) &&  // Snapes_Office (map 29) has none either: cutscenes and dispatchers only
           state.script_actor_count > 0 &&
           state.authored_light_count > 0 &&
           state.intro_cutscene.available &&
           state.audio.DialogueClipCount() == ExpectedSceneAudioClipCount(state.frontend.assets) &&
           state.audio.IsConfigured() &&
           state.spell_targets.TargetCount() ==
               state.character_draws.size();
}

bool QuestScene::IsCutscenePlaying() const {
    return state_->intro_cutscene.playing&&!state_->intro_cutscene.control_released;
}

bool QuestScene::GetCinematicCameraPosition(
    std::array<float, 3>* const output) const {
    if (output == nullptr || !IsCutscenePlaying() ||
        state_->frontend.PausesWorld() ||
        !state_->intro_cutscene.camera_active ||
        !state_->intro_cutscene.camera_position_valid) return false;
    *output = state_->intro_cutscene.camera_position;
    return true;
}

bool QuestScene::GetCinematicCameraPose(ViewPose* output,bool* first_person) const {
    if(first_person)*first_person=false;
    if(!output)return false;
    const auto& scene=state_->intro_cutscene;
    if(!IsCutscenePlaying()||state_->frontend.PausesWorld())return false;
    const auto near_level=UseCollisionGrid(*state_);
    // Camera selection leaves authored tracks/cues and actor animation intact.
    // The actor root avoids the exaggerated vertical motion of a head bone.
    if(state_->frontend.vr.first_person_cutscenes){
        // A shot staged away from the pawn: the authored camera,
        // level (raised or lowered for a pitched shot), heading fixed at the cut (quest_cutscene_camera.h).
        if(const auto& shot=state_->cutscene_view.director;shot.authored()&&scene.camera_active&&scene.camera_position_valid)
            return BuildActorEye(AddVector(scene.camera_position,{0,shot.lift()-1,0}),shot.heading(),1,output);
        if(FirstPersonCutsceneEye(output)){
            if(first_person)*first_person=true;
            return true;
        }
    }
    // Keep the final exit moving with Harry in both camera modes. The twins'
    // follow scene temporarily releases its spectator camera during this walk.
    if((!scene.camera_active&&scene.object_name=="cutscene52")||scene.object_name=="cutscene60"){
        for(const auto& actor:state_->character_draws)if(actor.actor_reference==state_->harry_actor){
            auto focus=AddVector(actor.base_origin,actor.cutscene_offset);focus[1]+=1.3F;
            std::array<float,3> offset{-std::sin(actor.yaw)*3.0F,0.8F,-std::cos(actor.yaw)*3.0F},direction{};
            if(!NormalizeVector(offset,&direction))return false;
            const float length=std::min(3.1F,std::max(0.2F,BasicRayDistance(state_->collision_triangles,focus,direction)-0.2F));
            output->position=AddVector(focus,ScaleVector(direction,length));
            return BuildLookOrientation(output->position,focus,&output->orientation);
        }
    }
    if(!GetCinematicCameraPosition(&output->position))return false;
    if(auto target=CinematicTarget(scene,state_->character_draws)){
        if(state_->sneak.loaded)*target=AttachedCutsceneTarget(state_->world_audio,state_->doors,scene,*target);  // CutMark on a Mover
        return BuildLookOrientation(output->position,*target,&output->orientation);
    }
    output->orientation={0,0,0,1};return true;
}

bool QuestScene::IsGpuReady() const {
    return state_->pipeline != VK_NULL_HANDLE && state_->frontend_pipeline!=VK_NULL_HANDLE && state_->ghost_pipeline!=VK_NULL_HANDLE &&
           state_->vertex_buffer != VK_NULL_HANDLE &&
           state_->descriptor_set != VK_NULL_HANDLE &&
           state_->wand_pipeline != VK_NULL_HANDLE &&
           state_->effect_pipeline != VK_NULL_HANDLE &&
           state_->particle_pipeline != VK_NULL_HANDLE &&
           state_->particle_pipeline_layout != VK_NULL_HANDLE &&
           state_->wand_vertex_buffer != VK_NULL_HANDLE &&
           state_->guide_vertex_buffer != VK_NULL_HANDLE &&
           state_->glow_vertex_buffer != VK_NULL_HANDLE &&
           state_->particle_vertex_buffer != VK_NULL_HANDLE;
}

std::uint32_t QuestScene::VertexCount() const {
    return static_cast<std::uint32_t>(state_->vertices.size());
}

std::uint32_t QuestScene::TextureLayerCount() const {
    return state_->texture_layers;
}

std::uint32_t QuestScene::WandVertexCount() const {
    return static_cast<std::uint32_t>(state_->wand_vertices.size());
}

std::uint32_t QuestScene::AnimationFrameCount() const {
    return state_->animation_frame_count;
}

std::uint32_t QuestScene::CurrentAnimationFrame() const {
    return state_->current_animation_frame;
}

std::uint32_t QuestScene::CharacterCount() const {
    return static_cast<std::uint32_t>(state_->character_draws.size());
}

}  // namespace hpvr::quest
#else
}  // namespace
}  // namespace hpvr::quest
#endif
